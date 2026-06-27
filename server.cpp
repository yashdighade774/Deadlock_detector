#include "crow_all.h"
#include <iostream>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <thread>
#include <mutex>
#include <chrono>

using namespace std;

struct LockInfo {
    string exclusive_holder = "";
    unordered_set<string> shared_holders;
};

struct WaitRequest {
    string resource;
    string lock_type; 
};

// Global State
unordered_map<string, LockInfo> lock_table;     
unordered_map<string, WaitRequest> waiting_for; 
unordered_map<string, unordered_set<string>> wait_for_graph;
mutex mtx;

void rebuild_graph() {
    wait_for_graph.clear();
    for (auto const& [tx, request] : waiting_for) {
        string res = request.resource;
        string type = request.lock_type;
        
        if (lock_table.find(res) != lock_table.end()) {
            LockInfo info = lock_table[res];
            
            if (type == "S" && !info.exclusive_holder.empty()) {
                if (tx != info.exclusive_holder) wait_for_graph[tx].insert(info.exclusive_holder);
            }
            else if (type == "X") {
                if (!info.exclusive_holder.empty() && tx != info.exclusive_holder) {
                    wait_for_graph[tx].insert(info.exclusive_holder);
                }
                for (string s_holder : info.shared_holders) {
                    if (tx != s_holder) wait_for_graph[tx].insert(s_holder);
                }
            }
        }
    }
}

bool has_cycle_dfs(string u, unordered_map<string, int>& visited, vector<string>& path, vector<string>& cycle) {
    visited[u] = 1;
    path.push_back(u);
    for (string v : wait_for_graph[u]) {
        if (visited[v] == 1) {
            auto it = find(path.begin(), path.end(), v);
            cycle.assign(it, path.end());
            return true;
        } else if (visited[v] == 0) {
            if (has_cycle_dfs(v, visited, path, cycle)) return true;
        }
    }
    path.pop_back();
    visited[u] = 2;
    return false;
}

void deadlock_detector_loop() {
    while (true) {
        this_thread::sleep_for(chrono::milliseconds(2000));
        lock_guard<mutex> lock(mtx);
        rebuild_graph();

        unordered_map<string, int> visited;
        vector<string> path;
        vector<string> cycle;
        bool deadlock_found = false;

        for (auto const& [tx, neighbors] : wait_for_graph) {
            if (visited[tx] == 0) {
                if (has_cycle_dfs(tx, visited, path, cycle)) {
                    deadlock_found = true;
                    break;
                }
            }
        }

        if (deadlock_found && !cycle.empty()) {
            string victim = cycle.back();
            cout << "[DEADLOCK DETECTED] Aborting victim: " << victim << endl;
            
            waiting_for.erase(victim);
            for (auto& [res, info] : lock_table) {
                if (info.exclusive_holder == victim) info.exclusive_holder = "";
                info.shared_holders.erase(victim);
            }
            rebuild_graph();
        }
    }
}

bool try_lock(string tx_id, string res, string type) {
    auto& info = lock_table[res];
    if (type == "S") {
        if (info.exclusive_holder.empty()) {
            info.shared_holders.insert(tx_id);
            return true;
        }
    } else if (type == "X") {
        if (info.exclusive_holder.empty() && info.shared_holders.empty()) {
            info.exclusive_holder = tx_id;
            return true;
        }
    }
    waiting_for[tx_id] = {res, type};
    return false;
}

int main() {
    crow::SimpleApp app;

    // Route to expose live state
    CROW_ROUTE(app, "/state")([](){
        lock_guard<mutex> lock(mtx);
        rebuild_graph();
        
        crow::json::wvalue response;
        for(auto const& [res, info] : lock_table) {
            if (!info.exclusive_holder.empty()) {
                response["lock_table"][res]["type"] = "Exclusive (X)";
                response["lock_table"][res]["holders"][0] = info.exclusive_holder;
            } else if (!info.shared_holders.empty()) {
                response["lock_table"][res]["type"] = "Shared (S)";
                int i = 0;
                for (string tx : info.shared_holders) {
                    response["lock_table"][res]["holders"][i++] = tx;
                }
            }
        }

        vector<crow::json::wvalue> edges_json;
        for (auto const& [u, neighbors] : wait_for_graph) {
            for (string v : neighbors) {
                crow::json::wvalue edge;
                edge["from"] = u;
                edge["to"] = v;
                edges_json.push_back(edge);
            }
        }
        response["edges"] = move(edges_json);
        return response;
    });

    // Custom lock input endpoint
    CROW_ROUTE(app, "/request-lock")([](const crow::request& req){
        auto tx = req.url_params.get("tx");
        auto res = req.url_params.get("res");
        auto type = req.url_params.get("type");
        
        if (!tx || !res || !type) {
            return crow::json::wvalue({{"status", "error"}, {"message", "Missing parameters"}});
        }
        
        lock_guard<mutex> lock(mtx);
        bool granted = try_lock(tx, res, type);
        rebuild_graph();
        
        return crow::json::wvalue({{"status", "success"}, {"granted", granted}});
    });

    // Reset Engine state
    CROW_ROUTE(app, "/clear")([](){
        lock_guard<mutex> lock(mtx);
        lock_table.clear();
        waiting_for.clear();
        wait_for_graph.clear();
        return crow::json::wvalue({{"status", "cleared"}});
    });

    thread(deadlock_detector_loop).detach();
    app.port(18080).multithreaded().run();
}

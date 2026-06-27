#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include <utility>
#include <cstddef>
#include <sstream>

namespace crow {

struct request {
    struct params {
        const char* get(const char*) const { return nullptr; }
    } url_params;
};

struct SimpleApp {
    SimpleApp& port(int) { return *this; }
    SimpleApp& multithreaded() { return *this; }
    void run() {}
};

namespace json {
struct wvalue {
    std::unordered_map<std::string, wvalue> object;
    std::vector<wvalue> array;
    std::string text;
    enum class kind_t { null, string, object, array } kind = kind_t::null;

    wvalue() = default;
    wvalue(std::initializer_list<std::pair<const char*, const char*>> init) {
        kind = kind_t::object;
        for (const auto& [k, v] : init) object[k] = wvalue(std::string(v));
    }
    wvalue(std::initializer_list<std::pair<const char*, bool>> init) {
        kind = kind_t::object;
        for (const auto& [k, v] : init) object[k] = wvalue(v);
    }
    wvalue(std::initializer_list<std::pair<const char*, std::string>> init) {
        kind = kind_t::object;
        for (const auto& [k, v] : init) object[k] = wvalue(v);
    }
    explicit wvalue(const std::string& value) : text(value), kind(kind_t::string) {}
    explicit wvalue(bool value) : text(value ? "true" : "false"), kind(kind_t::string) {}
    explicit wvalue(std::vector<wvalue> value) : array(std::move(value)), kind(kind_t::array) {}

    template <typename T>
    wvalue& operator[](const T& key) {
        if (kind != kind_t::object) {
            kind = kind_t::object;
            object.clear();
        }
        std::ostringstream oss;
        oss << key;
        return object[oss.str()];
    }

    wvalue& operator[](const std::string& key) {
        if (kind != kind_t::object) {
            kind = kind_t::object;
            object.clear();
        }
        return object[key];
    }

    wvalue& operator[](std::size_t index) {
        if (kind != kind_t::array) {
            kind = kind_t::array;
            array.clear();
        }
        if (index >= array.size()) array.resize(index + 1);
        return array[index];
    }

    template <typename T>
    wvalue& operator=(const T& value) {
        text = std::to_string(value);
        kind = kind_t::string;
        return *this;
    }

    wvalue& operator=(const std::string& value) {
        text = value;
        kind = kind_t::string;
        return *this;
    }

    wvalue& operator=(const char* value) {
        text = value ? value : "";
        kind = kind_t::string;
        return *this;
    }

    wvalue& operator=(std::vector<wvalue> value) {
        array = std::move(value);
        kind = kind_t::array;
        return *this;
    }
};
} // namespace json

namespace detail {
struct route_registrar {
    template <typename Handler>
    route_registrar& operator()(Handler&&) {
        return *this;
    }
};
} // namespace detail

} // namespace crow

#define CROW_ROUTE(app, path) ::crow::detail::route_registrar{}

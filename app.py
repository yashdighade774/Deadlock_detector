import streamlit as st
import requests 
import networkx as nx
import matplotlib.pyplot as plt
import time

st.set_page_config(page_title="Custom DBMS Lock Monitor", layout="wide")
st.title("🖥️ Interactive Lock Compatibility & Deadlock Simulator")

BACKEND_URL = "http://localhost:18080"
col1, col2 = st.columns([1, 1.5])

with col1:
    st.subheader("📥 Inject Custom Lock Request")
    
    # Input Form Fields
    tx_input = st.text_input("Transaction ID", value="T1", help="e.g., T1, T2, T3").strip()
    res_input = st.text_input("Data Item Name", value="A", help="e.g., A, B, C").strip()
    lock_type = st.radio("Lock Mode Type", ["Shared (S)", "Exclusive (X)"], horizontal=True)
    
    type_code = "S" if "Shared" in lock_type else "X"

    if st.button("Submit Request to Engine", use_container_width=True):
        if tx_input and res_input:
            try:
                params = {"tx": tx_input, "res": res_input, "type": type_code}
                res = requests.get(f"{BACKEND_URL}/request-lock", params=params).json()
                if res.get("status") == "success":
                    if res.get("granted"):
                        st.success(f"Granted: {tx_input} successfully locked item {res_input}!")
                    else:
                        st.warning(f"Blocked: {tx_input} added to waitlist for item {res_input}.")
            except Exception:
                st.error("Error communicating with C++ backend engine.")
        else:
            st.error("Please enter valid transaction and resource strings.")

    if st.button("🗑️ Clear Entire Database Engine State", use_container_width=True, type="secondary"):
        try:
            requests.get(f"{BACKEND_URL}/clear")
            st.toast("System cache cleared successfully!")
        except Exception:
            pass

# Fetch engine stats
try:
    data = requests.get(f"{BACKEND_URL}/state").json()
    lock_table = data.get("lock_table", {})
    edges = data.get("edges", [])
except Exception:
    lock_table, edges = {}, []

with col1:
    st.markdown("---")
    st.subheader("Current Lock Allocation Table")
    if lock_table:
        for res, details in lock_table.items():
            l_type = details.get("type", "Unknown")
            holders = ", ".join(details.get("holders", []))
            st.info(f"💾 **Resource {res}** ── Mode: `{l_type}` held by: **[{holders}]**")
    else:
        st.write("Lock table is currently clean.")

with col2:
    st.subheader("Real-time Dependency Graph View")
    G = nx.DiGraph()
    for edge in edges:
        G.add_edge(edge["from"], edge["to"])

    if len(G.edges) > 0:
        fig, ax = plt.subplots(figsize=(6, 4.5))
        has_cycle = True
        try:
            nx.find_cycle(G)
        except nx.NetworkXNoCycle:
            has_cycle = False

        pos = nx.spring_layout(G)
        node_colors = ["#ff4d4d" if has_cycle else "#2ecc71" for node in G.nodes]
        
        nx.draw_networkx_nodes(G, pos, node_color=node_colors, node_size=1400, ax=ax)
        nx.draw_networkx_edges(G, pos, edge_color="red" if has_cycle else "#7f8c8d", width=2, arrowstyle="->", arrowsize=25, ax=ax)
        nx.draw_networkx_labels(G, pos, font_color="white", font_weight="bold", font_size=12, ax=ax)
        st.pyplot(fig)
        
        if has_cycle:
            st.error("Deadlock Detected! Background DFS algorithm is actively resolving this cycle.")
    else:
        st.success(" Execution Stack Clear: No transactional conflicts detected.")

time.sleep(1.5)
st.rerun()

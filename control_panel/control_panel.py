"""
SENG3030 Project Prototype - Control Panel

Listens to SENG3030/# and lists every topic seen (plus a <user>/<sensor>/#
group for each) so a topic can be picked with one click.

All settings and default topics come from config.json.
Requires: pip install paho-mqtt
"""

import json
import queue
import tkinter as tk

import paho.mqtt.client as mqtt

with open("config.json") as f:
    cfg = json.load(f)

events = queue.Queue()  # MQTT thread -> GUI thread
topics = set(cfg["default_topics"])


#  MQTT
def on_connect(client, userdata, flags, reason_code, properties):
    client.subscribe("SENG3030/#")
    events.put(("status", f"Connected ({reason_code})"))


def on_message(client, userdata, msg):
    events.put(("topic", msg.topic))


client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
client.username_pw_set(cfg["username"], cfg["password"])
client.tls_set()
client.on_connect = on_connect
client.on_message = on_message
client.connect_async(cfg["broker"], cfg["port"])
client.loop_start()


# GUI
root = tk.Tk()
root.title("SENG3030 Control Panel")
root.geometry("600x500")

tk.Label(root, text="Topics seen on SENG3030/# (click to select):").pack(anchor="w", padx=8)
listbox = tk.Listbox(root, font=("Consolas", 10))
listbox.pack(fill="both", expand=True, padx=8)

row = tk.Frame(root)
row.pack(fill="x", padx=8, pady=8)
tk.Label(row, text="Topic:").pack(side="left")
filter_entry = tk.Entry(row)
filter_entry.pack(side="left", fill="x", expand=True, padx=5)

status = tk.StringVar(value="Connecting...")
tk.Label(root, textvariable=status, anchor="w").pack(fill="x", padx=8, pady=(0, 8))


def refresh_list():
    listbox.delete(0, "end")
    for t in sorted(topics):
        listbox.insert("end", t)


def on_select(event):
    sel = listbox.curselection()
    if sel:
        filter_entry.delete(0, "end")
        filter_entry.insert(0, listbox.get(sel[0]))


listbox.bind("<<ListboxSelect>>", on_select)


def poll():
    changed = False
    while not events.empty():
        kind, value = events.get()
        if kind == "status":
            status.set(value)
        elif kind == "topic":
            parts = value.split("/")
            if parts[-1] in ("subscribe", "unsubscribe"):
                continue  # skip control messages
            new = {value}
            if len(parts) >= 5:  # SENG3030/Day/user/sensor/... -> group
                new.add("/".join(parts[:4]) + "/#")
            if not new <= topics:
                topics.update(new)
                changed = True
    if changed:
        refresh_list()
    root.after(200, poll)


refresh_list()
poll()
root.mainloop()
client.loop_stop()

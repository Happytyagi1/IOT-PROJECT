"""
SENG3030 Project Prototype - Control Panel
Team: happy7470 (Happy Tyagi), dattu1022 (Donald Attu)

Listens to SENG3030/#, lists every topic seen (plus a <user>/<sensor>/# group
for each), and tells a device what to subscribe to / unsubscribe from by
publishing the topic filter on:
    SENG3030/<Day>/<my user>/<device>/subscribe
    SENG3030/<Day>/<my user>/<device>/unsubscribe

All settings and default topics come from config.json.
Requires: pip install paho-mqtt
"""

import json
import queue
import tkinter as tk
from tkinter import ttk

import paho.mqtt.client as mqtt

with open("config.json") as f:
    cfg = json.load(f)

events = queue.Queue()  # MQTT thread -> GUI thread
topics = set(cfg["default_topics"])


#  MQTT
def on_connect(client, userdata, flags, reason_code, properties):
    client.subscribe("SENG3030/#")
    events.put(("status", f"Connected ({reason_code})"))


def on_disconnect(client, userdata, flags, reason_code, properties):
    events.put(("status", "Disconnected - retrying"))


def on_message(client, userdata, msg):
    events.put(("topic", msg.topic))


client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
client.username_pw_set(cfg["username"], cfg["password"])
client.tls_set()
client.on_connect = on_connect
client.on_disconnect = on_disconnect
client.on_message = on_message
client.connect_async(cfg["broker"], cfg["port"])
client.loop_start()


def send(action):
    if not client.is_connected():
        status.set("Not connected to broker")
        return
    device = device_box.get()
    topic_filter = filter_entry.get().strip()
    if not device or not topic_filter:
        status.set("Pick a device and a topic first")
        return
    control_topic = f"SENG3030/{cfg['day']}/{cfg['username']}/{device}/{action}"
    client.publish(control_topic, topic_filter)
    status.set(f"{action}: {device} -> {topic_filter}")


def send_defaults():
    if not client.is_connected():
        status.set("Not connected to broker")
        return
    device = device_box.get()
    if not device:
        status.set("Pick a device first")
        return
    control_topic = f"SENG3030/{cfg['day']}/{cfg['username']}/{device}/subscribe"
    for topic_filter in cfg["default_topics"]:
        client.publish(control_topic, topic_filter)
    status.set(f"Sent {len(cfg['default_topics'])} default topics to {device}")


# GUI
root = tk.Tk()
root.title("SENG3030 Control Panel")
root.geometry("600x500")

top = tk.Frame(root)
top.pack(fill="x", padx=8, pady=8)
tk.Label(top, text="Device:").pack(side="left")
device_box = ttk.Combobox(top, values=cfg["devices"], state="readonly", width=20)
device_box.current(0)
device_box.pack(side="left", padx=5)
tk.Button(top, text="Send defaults", command=send_defaults).pack(side="left", padx=2)

tk.Label(root, text="Topics seen on SENG3030/# (click to select):").pack(anchor="w", padx=8)
listbox = tk.Listbox(root, font=("Consolas", 10))
listbox.pack(fill="both", expand=True, padx=8)

row = tk.Frame(root)
row.pack(fill="x", padx=8, pady=8)
tk.Label(row, text="Topic:").pack(side="left")
filter_entry = tk.Entry(row)
filter_entry.pack(side="left", fill="x", expand=True, padx=5)
tk.Button(row, text="Subscribe", command=lambda: send("subscribe")).pack(side="left", padx=2)
tk.Button(row, text="Unsubscribe", command=lambda: send("unsubscribe")).pack(side="left", padx=2)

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


def on_close():
    client.loop_stop()
    client.disconnect()
    root.destroy()


root.protocol("WM_DELETE_WINDOW", on_close)
refresh_list()
poll()
root.mainloop()

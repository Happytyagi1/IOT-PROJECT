"""
SENG3030 Project Prototype - Control Panel

Connects to the MQTT broker and listens to SENG3030/#.

All settings come from config.json.
Requires: pip install paho-mqtt
"""

import json
import queue
import tkinter as tk

import paho.mqtt.client as mqtt

with open("config.json") as f:
    cfg = json.load(f)

events = queue.Queue()  # MQTT thread -> GUI thread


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

status = tk.StringVar(value="Connecting...")
tk.Label(root, textvariable=status, anchor="w").pack(fill="x", padx=8, pady=(0, 8))


def poll():
    while not events.empty():
        kind, value = events.get()
        if kind == "status":
            status.set(value)
        elif kind == "topic":
            status.set(f"Last message: {value}")
    root.after(200, poll)


poll()
root.mainloop()
client.loop_stop()

"""FastAPI backend: website  ->  FastAPI (Pi)  ->  MQTT broker (Pi)  ->  ESP32  ->  LED

Topics
  home/led/<id>/set    backend publishes "ON" / "OFF"   (ESP32 listens)
  home/led/<id>/state  ESP32 publishes "ON" / "OFF"     (backend listens)
"""
import os
from contextlib import asynccontextmanager
from pathlib import Path

import paho.mqtt.client as mqtt
from fastapi import FastAPI, HTTPException
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel

# broker (mosquitto) runson the same Pi as this BackEnd
MQTT_HOST = os.getenv("MQTT_HOST", "localhost")
MQTT_PORT = int(os.getenv("MQTT_PORT", "1883"))


LEDS = {"1": "LED 1", "2": "LED 2"}          # id -> display name
led_state: dict[str, str | None] = {i: None for i in LEDS}   # "ON" / "OFF" / None (unknown)

# One shared MQTT client for the whole app. VERSION2 is the newer paho-mqtt 2.x
client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)


def on_connect(c, userdata, flags, reason_code, properties):
    print("MQTT connected:", reason_code) # runs every time when trying to reconnect to the broker
    c.subscribe("home/led/+/state") # resubscribes after each reconnect


def on_message(c, userdata, msg):
    parts = msg.topic.split("/")                  # home / led / <id> / state
    if len(parts) == 4 and parts[2] in led_state:
        value = msg.payload.decode().strip().upper()
        # Ignore any value thats incorrect
        if value in ("ON", "OFF"):
            led_state[parts[2]] = value


client.on_connect = on_connect
client.on_message = on_message


@asynccontextmanager
async def lifespan(app: FastAPI):
    client.connect_async(MQTT_HOST, MQTT_PORT)   # keeps retrying if the broker is down
    client.loop_start()                          # runs the MQTT network loop in a background thread
    yield                                        # <- the app serves requests while paused here
    client.loop_stop()
    client.disconnect()


app = FastAPI(title="ESP32 LED control", lifespan=lifespan)


class LedCommand(BaseModel):
    on: bool


@app.get("/api/leds")
def get_leds():
    return {
        "mqtt_connected": client.is_connected(),
        "leds": [{"id": i, "name": n, "state": led_state[i]} for i, n in LEDS.items()],
    }


@app.post("/api/leds/{led_id}")
def set_led(led_id: str, cmd: LedCommand):
    if led_id not in LEDS:
        raise HTTPException(404, "Unknown LED")
    if not client.is_connected():
        raise HTTPException(503, "Pi cannot reach the MQTT broker")
    payload = "ON" if cmd.on else "OFF"
    # qos=1, broker must acknowledge receipt 
    # retain,, broker keeps command so the ESP32 reboots or reconnects immediately receives the most recent desired state
    client.publish(f"home/led/{led_id}/set", payload, qos=1, retain=True)
    return {"id": led_id, "requested": payload}


# Serve the built React app (frontend/dist) from the same server.
dist = Path(__file__).resolve().parent.parent / "FrontEnd" / "projectapp" / "dist"
if dist.exists():
    app.mount("/", StaticFiles(directory=dist, html=True), name="web")
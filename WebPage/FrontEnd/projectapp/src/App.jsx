import { useEffect, useState } from "react";

export default function App() {
  const [data, setData] = useState({ mqtt_connected: false, leds: [] });
  const [pending, setPending] = useState({}); // id -> "ON" | "OFF" we are waiting on
  const [error, setError] = useState("");
  const [lastSent, setLastSent] = useState({});

  // remove 1 LED from the pending map
  const clearPending = (id) =>
    setPending((p) => {
      const n = { ...p };
      delete n[id];
      return n;
    });

  // Ask the backend for the latest LED state every second.
  useEffect(() => {
    let alive = true;
    const load = async () => {
      try {
        const response = await fetch("/api/leds");
        const json = await response.json();
        if (!alive) return;
        setData(json);
        setError("");
        // Clear "sending" once the ESP32 reports the state we asked for.
        setPending((p) => {
          const next = { ...p };
          json.leds.forEach((l) => {
            if (next[l.id] && next[l.id] === l.state) delete next[l.id];
          });
          return next;
        });
      } catch {
        // Network failure or invalid JSON
        if (alive) setError("Cannot reach the Pi.");
      }
    };
    load();
    const t = setInterval(load, 1000);
    return () => {
      alive = false;
      clearInterval(t);
    };
  }, []);

  // Called when a LED button is clicked: Flips the LED's state
  const toggle = async (led) => {
    const current = led.state ?? lastSent[led.id];
    const turnOn = current !== "ON";
    setLastSent((s) => ({...s, [led.id]: turnOn ? "ON" : "OFF" }));
    // Pending... so the buttom is disabled and shows "Sending to ESP32..."
    setPending((p) => ({ ...p, [led.id]: turnOn ? "ON" : "OFF" }));
    try {
      const response = await fetch(`/api/leds/${led.id}`, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ on: turnOn }),
      });
      if (!response.ok) throw new Error((await response.json()).detail);
      setError("");
    } catch (e) {
      clearPending(led.id);
      setError(e.message || "Command failed.");
    }
    // Stop waiting after 4 s if the ESP32 never confirms.
    setTimeout(() => clearPending(led.id), 4000);
  };

  return(
    <main>
      <header>
        <h1>LED CONTROL</h1>
        <span className={"pill " + (data.mqtt_connected ? "ok" : "bad")}>
          {data.mqtt_connected ? "Pi connected to broked" : "Broker Offline"}
        </span>
      </header>

      {error && <p className="error">{error}</p>}

       <div className="grid">
        {data.leds.map((led) => {
          const waiting = pending[led.id];
          const on = led.state === "ON";
          return (
            <button
              key={led.id}
              className={"led" + (on ? " on" : "")}
              onClick={() => toggle(led)}
              disabled={!!waiting}
            >
              <i />  {/* */}
              <strong>{led.name}</strong>
              <small>
                {waiting
                  ? "Sending to ESP32…"
                  : led.state === null
                  ? "Waiting for ESP32"
                  : on
                  ? "On, tap to turn off"
                  : "Off, tap to turn on"
                }
              </small>
            </button>
          );
        })}
      </div>
    </main>
  )


}
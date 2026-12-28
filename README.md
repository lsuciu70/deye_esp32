# deye_esp32

ESP32-C3 firmware that reads a **Deye hybrid inverter** over
Modbus RTU (RS485) and publishes the data to **MQTT / Home Assistant**. It also
serves a small live **web dashboard**.

Tested with a Deye SUN-15K-SG05LP3-EU-SM2. The register map follows the Deye
SG04LP3 / SG05LP3 family (three-phase, low-voltage battery, 2 MPPT).

**Single-phase** hybrids with a low-voltage battery (SG0xLP1, up to 4 MPPT) are
recognised by themselves and read with their own register map. This is
**experimental**: not tried on a real inverter yet, so compare the values with
its display. The EV charger is not supported with them. Other Deye families
(high-voltage, string inverters) use different registers and are not supported.

## Features

- Polls the inverter once per second: PV, battery, grid, load, inverter
  phases, temperatures, daily/total energies, TOU settings
- MQTT state JSON plus Home Assistant MQTT discovery (sensors appear
  automatically), with an availability topic and LWT; broker set on a web
  page, nothing is sent until one is configured
- Web dashboard at `http://<ip>/`: live power (PV, battery SOC, load,
  buying, selling) and today's energy
- Optional: a **Deye SUN-EVSE22K01 EV charger** on the dashboard and in Home
  Assistant, with charging profiles that follow the sun; off until set up
- WiFi setup from the browser: saved networks, optional static IP, fallback
  access point (LsuWifi library, included in [`lib/LsuWifi`](lib/LsuWifi))
- Firmware updates from the browser (`/update`) or over OTA, logs over Telnet

## Hardware

- ESP32-C3 board (built for `esp32-c3-devkitm-1`)
- RS485 transceiver module, ideally a **3.3 V** one (MAX3485 / SP3485)

### Wiring

| ESP32-C3 | RS485 module | Purpose |
| --- | --- | --- |
| GPIO 7 (TX) | DI | data to the inverter |
| GPIO 6 (RX) | RO | data from the inverter |
| GPIO 5 | DE + RE (tied together) | direction: HIGH = transmit, LOW = receive |
| GND | GND | common ground |
| 3V3 | VCC | module power |

The module's A / B side goes to the inverter's **Modbus** RJ45 port:

| Inverter RJ45 (Modbus port) | RS485 module | Purpose |
| --- | --- | --- |
| pin 6 | GND | signal ground |
| pin 7 | A | RS485 A |
| pin 8 | B | RS485 B |

- The pinout is the same on the **Modbus** and **Meter-485** ports, and the
  ESP was tested working on both. Prefer the Modbus port and keep Meter-485
  free for an energy meter (or another device): when a meter is configured,
  the inverter polls it on that port and two masters on one bus collide.
- RJ45 pin 1 is on the left when you hold the plug with the clip down and the
  contacts facing you.
- The ESP32-C3 GPIOs are **not 5 V tolerant**. A classic MAX485 powered from
  5 V drives 5 V on RO into GPIO 6; use a 3.3 V transceiver, or power the
  MAX485 from 3V3.
- The RJ45 pinout above comes from the inverter manual; other models may
  differ. Swapped A/B does no damage; the inverter just does not answer.
- Avoid GPIO 2, 8 and 9 (strapping pins) if you move the signals.

Pins are defined in [`include/config.h`](include/config.h). Modbus settings
(slave ID 1, 9600 baud 8N1, poll interval) are in
[`include/config_modbus.h`](include/config_modbus.h).

## Installing a ready-made board

For a board that already has the firmware on it. No programming needed.

1. **Connect it to the inverter** with a standard (straight-through) Ethernet
   cable, in the inverter's **Modbus** RJ45 port.
2. **Power the board.** With no known WiFi network in range it starts its own.
3. **Connect a phone** to the WiFi network `deye-esp32`, password `12345678`.
   If the phone warns that there is no internet, stay connected.
4. **Open `http://10.10.10.10/wifi`**, add your home network under
   *Add network*, press **Add**, then **Restart**.
5. **Go back to your home WiFi** and open `http://deye-esp32.local`. If that
   does not open, look up the IP of `deye-esp32` in the router. The dashboard
   should show **Online**.
6. **Optional, for Home Assistant:** set the broker on the **MQTT** page.

With a standard Ethernet cable the A and B wires cannot easily be swapped:
every pin goes straight to the same pin at the other end. Check them only if
you made the cable or the connector yourself (see [Wiring](#wiring)).

If the dashboard opens but stays offline, check that the cable is fully
plugged in at both ends and is in the Modbus port. With several boards, set
them up one at a time: they all use the same WiFi name.

New versions are installed [from the browser](#updating-from-the-browser).

## Building

Requires [PlatformIO](https://platformio.org/).

Everything needed is in this repo or downloaded by PlatformIO on the first
build. The WiFi library (LsuWifi v0.4.1 with small changes: hostname, page header) is bundled in
[`lib/LsuWifi`](lib/LsuWifi).

```sh
pio run
```

### Tests

The EV charger protocol, the charging profiles and the single-phase register
map have tests that run on the PC:

```sh
g++ -std=c++17 -Iinclude test/test_evse/test_evse.cpp -o /tmp/test_evse && /tmp/test_evse
g++ -std=c++17 -Iinclude test/test_evse/test_controller.cpp src/EvseController.cpp -o /tmp/test_controller && /tmp/test_controller
g++ -std=c++17 -Iinclude test/test_single_phase/test_single_phase.cpp -o /tmp/test_single_phase && /tmp/test_single_phase
```

## First setup

1. **Optional:** adjust [`include/config.h`](include/config.h):
   `MQTT_DEFAULT_BASE_TOPIC` (default for the base topic, also editable on
   the `/mqtt` page). The board's name (`deye-esp32`: access point and
   hostname) is set in [`platformio.ini`](platformio.ini).
2. **Flash over USB** the first time: `platformio.ini` uploads over OTA, so
   comment out `upload_protocol` and `upload_port` there, then:
   ```sh
   pio run -t upload
   ```
   Restore both lines (with the board's IP, step 5) for later OTA updates.
3. **Set up WiFi.** With no saved network the board starts its own access
   point:
   - connect a phone to `deye-esp32`, password `12345678`
   - open `http://10.10.10.10/wifi`, add your network, press **Restart**
4. The board joins your network. Find its IP in the router (hostname
   `deye-esp32`) or on the `/wifi` page / serial log. A DHCP reservation
   (MAC shown on `/wifi`) or a static IP set on `/wifi` keeps it fixed.
5. **Set up MQTT** at `http://<ip>/mqtt`: broker host, port, optional
   user / password, and the base topic (default `deye_hub/solar`; data goes
   to `<base>/state` and `<base>/availability`). Changes apply immediately.
   With the host empty, MQTT is disabled and nothing is sent.
6. Set `upload_port` in `platformio.ini` to that IP (with
   `upload_protocol = espota`) for OTA updates.

WiFi and MQTT settings are stored in NVS and survive firmware updates.
Each page has a reset button that deletes its settings:
- **Reset WiFi** (`/wifi`) deletes all networks and the AP settings and
  restarts; the board comes up as the default AP `deye-esp32` / `12345678`
  at `10.10.10.10`, so it has to be set up again from there.
- **Reset MQTT** (`/mqtt`) deletes the broker settings and the base topic;
  MQTT stays disabled until a broker is set again.

`pio run -t erase` wipes everything.

## Usage

| What | Where |
| --- | --- |
| Dashboard | `http://<ip>/` |
| State as JSON | `http://<ip>/api/state` |
| WiFi setup | `http://<ip>/wifi` |
| MQTT setup | `http://<ip>/mqtt` |
| EV charger setup | `http://<ip>/evse` |
| Firmware update | `http://<ip>/update` |
| Logs | `telnet <ip>` (port 23), or the USB serial monitor at 115200 |
| OTA update | `pio run -t upload` (uses `upload_port`) |

In AP mode the dashboard and OTA work at `10.10.10.10`; MQTT is paused.

The web pages have no password: anyone on the same network can change the
WiFi and MQTT settings or install firmware.

### Updating from the browser

No tools needed, only the new firmware file (such as
`deye-esp32.v1.0.1.bin`):

1. Open `http://<ip>/update` (or **Update** on the dashboard).
2. Choose the file and press **Update**.
3. Wait for "Update finished"; the page shows the new version.

WiFi and MQTT settings are kept. A wrong or damaged file is refused and the
installed firmware stays in place.

To make the file for others: raise `FW_VERSION` in
[`include/config.h`](include/config.h), run `pio run`, and send them
the file it creates, `release/deye-esp32.v<version>.bin`. Try it on your own
board first.

### Home Assistant

With the MQTT integration enabled in Home Assistant, the sensors are created
automatically (discovery prefix `homeassistant`) under the device
**Deye Inverter Bridge**. They become unavailable when the inverter stops
answering for 30 s or the board drops off MQTT.

### EV charger

For a Deye SUN-EVSE22K01 on the same network, wired to the inverter's **LOAD**
output. The board talks to it directly every 5 s, without the cloud.

1. Give the charger a fixed IP in the router.
2. On the **Charger** page (`http://<ip>/evse`) enter that IP, the serial of its **logger** (shown on
   the charger's own web page; it is not the charger's serial) and the maximum
   power the car and the wiring can take, then **Save**.
3. That is enough to charge at the maximum power. For anything else choose a
   profile on the dashboard, under **EV Charging**, or in Home Assistant.

Solar only and Local only last for **one charging session**: once the car has
charged and then stopped by itself for 5 minutes (full, unplugged or stopped
from the car), the profile goes back to Free charging. A pause made by the board,
such as for lack of sun, does not end the session.

| Profile | What it does |
| --- | --- |
| Free charging (default) | Sets the maximum power once, then does not interfere. The car can also draw from the house battery, down to the level set in the inverter, and from the grid. |
| Solar only | Follows the surplus sun. The car comes before charging the house battery; nothing is taken from the battery or the grid. Stops when there is not enough sun. |
| Local only | Sun and house battery, no grid. Stops when the battery falls to the level set on `/evse` (30 % by default, resumes 5 % higher) or the grid would be needed. |

- The charger cannot go below about 4.2 kW (three phases, 6 A), so charging
  starts at 4.5 kW available and stops under 4 kW.
- Changes are not instant: after a cloud or when a large consumer starts, the
  battery or the grid can help out for up to a minute or so.
- It starts 30 s after a profile is chosen if there is enough power, and 5 min
  after power returns (15 min if it had stopped because of the grid). The limit
  is raised at most every 5 min, to spare the charger's memory.
- Solar only and Local only stop charging after a minute without inverter data.
  If the board itself loses power or WiFi, the charger keeps its last limit:
  the maximum in Free charging, possibly 0 in the middle of the other two.
- Solar only needs an inverter that sells its surplus. Without selling, a full
  battery makes it reduce the PV power and the surplus cannot be seen.
- To remove the charger, choose Free charging first, then save an empty IP.
  Otherwise its limit may stay at 0.

Home Assistant gets a **Deye EV Charger** device: state on `<base>/evse/state`,
profile commands on `<base>/evse/profile/set`. Its sensors become unavailable
60 s after the last reading.

### Watchdog

If no MQTT state is published for 15 minutes while connected to WiFi with a
broker configured, the board reboots. The watchdog is paused in AP mode and
while MQTT is disabled.

## Project layout

| Path | Contents |
| --- | --- |
| `src/main.cpp` | Poll loop: Modbus read, then publish |
| `src/ModbusEngine.cpp` | Register blocks and value decoding |
| `src/NetworkManager.cpp` | WiFi (LsuWifi), MQTT, discovery, OTA, Telnet |
| `src/WebUi.cpp`, `include/web_page.h` | Dashboard, `/api/state`, `/mqtt` and `/update` pages |
| `lib/LsuWifi/` | WiFi manager: saved networks, access point, `/wifi` page |
| `src/EvseClient.cpp` | EV charger: polling task, settings |
| `src/EvseController.cpp` | EV charger: charging profiles, decides the limit |
| `src/EvseManager.cpp` | EV charger: connects the readings, the profile and the settings |
| `include/EvseProtocol.h` | EV charger: Solarman V5 frames, register decoding |
| `include/config_evse.h` | EV charger: register addresses, thresholds, timings |
| `test/test_evse/` | PC tests of the EV charger protocol and profiles |
| `include/config.h` | Pins, MQTT topics, hostname |
| `include/config_modbus.h` | Modbus register addresses, three-phase |
| `include/SinglePhase.h` | Register map and decoding, single-phase |
| `test/test_single_phase/` | PC tests of the single-phase register map |
| `scripts/release_name.py` | Creates `release/deye-esp32.v<version>.bin` after a build |

## License

MIT, see [LICENSE](LICENSE).

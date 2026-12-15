# ESP32 Web GUI - Smart Stock Ticker & Weather Dashboards

This is a comprehensive, WiFi-enabled, touch-screen smart ticker for stocks, weather, and time. It's built for the "Cheap Yellow Display" (CYD) ESP32 board and is controlled by a modern, responsive web interface that includes Over-the-Air (OTA) update capabilities and persistence. In my case, this has been built for the TENSTAR ESP32 variant, readily found on the likes of AliExpress. (ILI9342 / ILI9341 with TOUCH XPT2046)

The device automatically rotates through user-defined lists of stocks and weather locations. The screen can be tapped at any time to toggle between modes.

![1763383603735](image/README/1763383603735.png)

![1763383813489](image/README/1763383813489.jpg)

![1763384060312](image/README/1763384060312.png)

## Features

* **Two-Mode Display:** Rotates between two pages:
  * **Stocks:** Displays the ticker, current price, day's change, and a High/Low/Current price bar.
  * **Weather:** Shows the current temperature, a description, and a 3-day forecast (day, description, high/low).
* **Touch Interface:** Tap the screen to toggle between the Stock and Weather pages.
* **Persistence:** All user settings (rotation lists, list order, timer interval, WiFi credentials) are  **saved to the ESP32's flash memory (LittleFS)** . They are automatically reloaded on reboot.
* **mDNS Address:** Access the Web GUI from any device on your network at  **`http://esp32-ticker.local`** .
* **Full Web Control Panel:** A multi-tabbed web interface for full control:
  * **One-Off Fetch:** Instantly fetch a specific stock or weather location.
  * **Rotation:**
    * Add/remove items from the Stock and Weather lists.
    * **Drag-and-Drop** to re-order lists.
    * **Configurable Timer:** Set the page rotation interval (10-sec minimum).
    * **Restore Defaults:** A "factory reset" button to restore the lists from your `secrets.cpp` file.
  * **Network Config:** Change the WiFi network. The device saves the new credentials to flash.
  * **OTA (Over the air) Updates:** Upload new `firmware.bin` files directly from your browser.
* **Smart APIs:**
  * **Stocks:** Uses the Finnhub API for real-time quotes (High, Low, Current).
  * **Weather:** Uses the Open-Meteo API, including the Geocoding API to find any location by name.
* **Private Secrets:** All personal information (API keys, WiFi credentials, default lists) is stored in the `src/secrets.cpp` file

## How It Works: Project Architecture

This project runs entirely on the ESP32, which acts as both a web server and a data-fetching client.

1. **ESP32 as a Web Server:** The device runs an `AsyncWebServer`. When you visit `http://esp32-ticker.local`, you are loading the HTML/CSS/JavaScript  *directly from the ESP32's memory* .
2. **Web GUI Control:** When you add a new stock in the web GUI, your browser sends an API call (e.g., `/add_stock?ticker=TSLA`) back to the ESP32. The server code in `web_server.cpp` receives this, updates the list in memory, and **saves the new list to a JSON file on the flash** using LittleFS.
3. **ESP32 as a Client:** The device's main loop in `main.cpp` is responsible for displaying data. When it's time to fetch an update (e.g., for "NVDA"), the ESP32 acts as a client. It sends its *own* HTTP request out to the internet to the F**innhub API,** gets the stock price, and then draws it on the screen.
4. **Weather Geocoding:** When fetching weather for "London", the device *first* sends a request to the **Open-Meteo Geocoding API** to get the latitude and longitude. Once it has those, it sends a *second* request to the **Open-Meteo Forecast API** to get the current weather and 3-day forecast.
5. **OTA Updates:** When you upload a `firmware.bin` file, the ESP32 web server receives the binary data and writes it to its own inactive flash partition. It then reboots itself to load the new firmware.

## Hardware Requirements

* **Board:** Guition **JC4827W543** (AliExpress) - ESP32-S3 (8MB octal PSRAM, 4MB flash)
* **Display:** 4.3" 480x272 IPS, **NV3041A** driver on a QSPI bus (driven with Arduino_GFX)
* **Touch Controller:** XPT2046 (resistive), on its own SPI bus

All pins are defined in `src/config.h`.

## Software Requirements

* [Visual Studio Code](https://code.visualstudio.com/) + [PlatformIO IDE Extension](https://platformio.org/platformio-ide)
  (or the `pio` command line)

## 1. Project Setup (For a New User)

### Step 1: Clone or Download the Code

Download the `.zip` or clone this repository to your computer.

### Step 2: `platformio.ini`

Nothing to configure: `platformio.ini` already targets the JC4827W543
(ESP32-S3, `qio_opi` PSRAM, 4MB flash, `min_spiffs.csv` partitions for OTA + LittleFS)
and lists all libraries. Unlike the original CYD version, **no library file needs to be
edited by hand** (there is no `TFT_eSPI/User_Setup.h` step any more).

### Step 3: Touch Calibration (Optional)

The default values work for this board. If taps are off, open
`http://esp32-ticker.local/calibrate_touch` and tap the center of the 4 targets shown
on the screen. The result is saved in flash.

### Step 4: Create Your `secrets.cpp` File (CRITICAL)

To keep your private keys and credentials safe, this project uses a `secrets.cpp` file which is **not** committed to GitHub.

1. In the `src/` folder, find the file `secrets.cpp.example`.
2. **Rename** this file to  **`secrets.cpp`** .
3. Open the new `secrets.cpp` and fill in your details:
   * `ssid`: Your WiFi network name.
   * `password`: Your WiFi password.
   * `finnhub_api_key`: Your free API key from [finnhub.io](https://finnhub.io "null").
   * `defaultStockList`: The default stocks to load if no saved list is found.
   * `defaultWeatherList`: The default locations to load.

### Step 5: Create `.gitignore` File

In the **root** of your project (the same folder as `platformio.ini`), create a file named `.gitignore` and add the following lines. This prevents you from ever accidentally uploading your private `secrets.cpp` file to GitHub (If you choose to do this).

```
# PlatformIO
.pio
.vscode

# Personal Secrets
src/secrets.cpp
```

### Step 6: First-Time Flash (via USB)

Flash the project once via USB (the ESP32-S3 native USB port, no `BOOT` button needed):

1. **Plug in** the board (it shows up as `/dev/ttyACM0` on Linux).
2. In PlatformIO click **"Upload"** (or run `pio run -t upload`).
3. Open the **"Monitor"** (`pio device monitor`) to see the device boot up and print its IP address.

On first boot the LittleFS partition is formatted automatically.

## 2. How to Use

### On the Device

* **Screen:** The device will boot and display the first stock in your list. The network info is in the top-right.
* **Touch:** Tap the screen *at any time* to toggle between the  **Stock** and **Weather** pages.
* **Rotation:** Every X seconds (default 60, but configurable in the GUI), the device will automatically load the next item in the active list (e.g., it will cycle through all stocks, and if you switch to weather, it will cycle through all locations).

### The Web GUI

Open a browser on your phone or computer and go to: **`http://esp32-ticker.local or the assigned internal ip address (displayed on the esp32 screen)`**

The web interface has four tabs:

* **One-Off Fetch:** Lets you immediately fetch any stock or weather location. This also resets the rotation timer.
* **Rotation:** This is the main settings page.
  * **Configurable Timer:** Set the rotation interval in seconds (10s min).
  * **Rotation Lists:** See the lists of all stocks and locations in the rotation.
  * **Drag-and-Drop:** Drag items to re-order the lists.
  * **Add/Remove:** Add new items by typing in the box and clicking "Add". Remove items by clicking the **`×`** icon.
  * **Restore Defaults:** Click the button to clear your custom lists and restore the ones from `secrets.cpp`.
* **Network:**
  * Shows the WiFi network you are currently connected to.
  * Lets you enter a new SSID and Password to connect to a different network. The device will save this to flash and reboot.
* **Update:**
  * This tab lets you update the device's firmware wirelessly.
  * After you make changes to the code, click **"Build"** in PlatformIO (do NOT click Upload).
  * Find the new `firmware.bin` file in your project's `.pio/build/esp32dev/` folder.
  * Click "Choose File" on the web page, select that `firmware.bin` file, and click "Upload & Update".
  * The device will show an "OTA Update..." message on its screen, update itself, and reboot with the new code.

---

## Credits

* Original project: [esp32-web-gui](https://github.com/Double77x/esp32-web-gui) by **Double77x**.
* This fork (MarketScreen-ESP32) was extended and reworked by **Sinayel**, with the help of [Claude](https://claude.com/claude-code) (Anthropic's AI assistant).

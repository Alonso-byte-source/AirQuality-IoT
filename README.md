# AirQuality IoT

ESP32-based indoor air monitoring and automatic filtration control with local neural inference, Flask, MySQL and a web dashboard.

## Setup
1. Install Arduino IDE, ESP32 board support and Adafruit CCS811 library. Follow Hardware/WiringDiagram.
2. Run Database/IoT.sql in MySQL and register the device.
3. In Backend run `pip install -r requirements.txt`, configure local database credentials and run `python app.py`.
4. Configure the ESP32 Wi-Fi and server URL (`http://<PC-LAN-IP>:5000/api/measurements`). Upload the final sketch.
5. Open `http://localhost:5000/` and verify new measurements.

## Documentation
- [Project booklet](Documentation/AirQuality_Booklet.pdf)
- [References](Documentation/References.md)
- Firmware, backend, database, training code and evidence are organized in their respective folders.

## Limitations
The MLP was trained for three time steps; the documented firmware uses four instantaneous inputs and eight zeros. Predictive accuracy and filtration efficacy are not validated. The project is a prototype, not a certified air-quality instrument.

## Authors
Alonso Vega Reséndiz and Juan Manuel Ruiz López — Tecnológico de Monterrey, Campus Querétaro.

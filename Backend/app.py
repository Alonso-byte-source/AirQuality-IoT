from flask import Flask, request, jsonify, render_template
import mysql.connector

#http://localhost:5000/api/measurements

app = Flask(__name__)

#Conexión MySQL
def conectarDB():
    return mysql.connector.connect(
        host = "localhost",
        port = 3306,
        user = "Alonso",
        password = "Alonso-678",
        database = "IoT"
    )

#Ruta principal
@app.route("/")
def inicio():
    return render_template("index.html")

#Consultar dispositivos
@app.route("/api/devices", methods=["GET"])
def obtenerDispositivos():
    conexion = conectarDB()
    cursor = conexion.cursor(dictionary = True)
    cursor.execute("SELECT * FROM Device")
    resultados = cursor.fetchall()
    cursor.close()
    conexion.close()
    return jsonify(resultados)

#Consultar mediciones
@app.route("/api/measurements", methods=["GET"])
def obtenerMediciones():

    conexion = conectarDB()
    cursor = conexion.cursor(dictionary=True)

    cursor.execute("""
        SELECT *
        FROM Measurement
        ORDER BY MeasurementID DESC
        LIMIT 100
    """)

    resultados = cursor.fetchall()

    cursor.close()
    conexion.close()

    return jsonify(resultados)

#Guardar mediciones
@app.route("/api/measurements", methods=["POST"])
def guardarMedicion():

    datos = request.get_json(silent = True)

    campos = [
        "device_id", "eco2", "tvoc",
        "pm25", "pm10", "prediction", "relay"
    ]

    if not isinstance(datos, dict) or any(
        campo not in datos or datos[campo] is None
        for campo in campos
    ):
        return jsonify({
            "error": "Datos incompletos o invalidos"
        }), 400

    conexion = conectarDB()
    cursor = conexion.cursor()

    sql = """
        INSERT INTO Measurement(
            DeviceID,
            eCO2,
            TVOC,
            PM25,
            PM10,
            Prediction,
            RelayStatus
        )
        VALUES (%s, %s, %s, %s, %s, %s, %s)
    """

    valores = (
        datos["device_id"],
        datos["eco2"],
        datos["tvoc"],
        datos["pm25"],
        datos["pm10"],
        datos["prediction"],
        datos["relay"]
    )

    cursor.execute(sql, valores)
    conexion.commit()

    cursor.close()
    conexion.close()

    return jsonify({
        "message": "Medicion registrada correctamente"
    }), 201

if __name__ == "__main__":

    print("Archivo ejecutado:", __file__)
    print("Carpeta principal:", app.root_path)
    print("Carpeta HTML:", app.template_folder)
    print(app.url_map)

    app.run(host="0.0.0.0", port=5000)

if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000)


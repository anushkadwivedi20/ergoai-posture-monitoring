from flask import Flask, request, jsonify
from flask_cors import CORS
from flask_socketio import SocketIO, emit

app = Flask(__name__)
CORS(app)

# WebSocket server
socketio = SocketIO(app, cors_allowed_origins="*")

latest_data = {
    "pitch": None,
    "dist": None,
    "light": None,
    "alert": None
}

@app.route("/")
def home():
    return "ErgoAI Flask Server is running!"

# Receive ESP32 data
@app.route("/data", methods=["POST"])
def get_data():
    global latest_data
    data = request.get_json()

    if not data:
        return jsonify({"error": "No JSON received"}), 400

    print("Received:", data)
    latest_data = data

    # Send to all dashboards in real-time
    socketio.emit("update", data)

    return jsonify({"status": "ok"})

# API for polling dashboards
@app.route("/latest", methods=["GET"])
def get_latest():
    return jsonify(latest_data)

if __name__ == "__main__":
    print(" Starting Flask + WebSocket server on port 5000")
    socketio.run(app, host="0.0.0.0", port=5000)

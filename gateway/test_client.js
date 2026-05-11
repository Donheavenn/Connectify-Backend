const WebSocket = require("ws");

const ws = new WebSocket("ws://localhost:3001");

ws.on("open", () => {
  console.log("Connected to gateway");

  // Change register to login if user already exists
  ws.send(JSON.stringify({
    action: "register",
    username: "don_test",
    phone: "70123456",
    password: "secret123"
  }));
});

ws.on("message", (data) => {
  const msg = JSON.parse(data.toString());
  console.log("Received:", msg);

  // After auth success, request user list
  if (msg.event === "auth_success") {
    ws.send(JSON.stringify({
      action: "list_users"
    }));

    ws.send(JSON.stringify({
      action: "list_rooms"
    }));
  }
});

ws.on("close", () => {
  console.log("Disconnected from gateway");
});

ws.on("error", (err) => {
  console.error("WebSocket error:", err.message);
});

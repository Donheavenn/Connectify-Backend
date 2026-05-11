const net = require("net");
const WebSocket = require("ws");

const WS_PORT = 3001;
const C_HOST = "127.0.0.1";
const C_PORT = 8080;

const USERNAME_LEN = 32;
const PHONE_LEN = 20;
const PAYLOAD_LEN = 256;
const MESSAGE_SIZE = 324;

const TYPES = {
  MSG_REGISTER: 1,
  MSG_LOGIN: 2,
  MSG_PRIVATE: 3,
  MSG_ROOM_CREATE: 4,
  MSG_ROOM_JOIN: 5,
  MSG_ROOM_MESSAGE: 6,
  MSG_LOGOUT: 7,
  MSG_SERVER_RESPONSE: 8,
  MSG_HISTORY_PRIVATE_REQUEST: 9,
  MSG_HISTORY_ROOM_REQUEST: 10,
  MSG_HISTORY_PRIVATE_RESPONSE: 11,
  MSG_HISTORY_ROOM_RESPONSE: 12,
  MSG_LIST_USERS_REQUEST: 13,
  MSG_LIST_USERS_RESPONSE: 14,
  MSG_LIST_ROOMS_REQUEST: 15,
  MSG_LIST_ROOMS_RESPONSE: 16,
  MSG_LIST_MEMBERS_REQUEST: 17,
  MSG_LIST_MEMBERS_RESPONSE: 18,
  MSG_ROOM_LEAVE: 19,
};

function safeInt(value, fallback) {
  const n = Number(value);
  return Number.isFinite(n) ? n : fallback;
}

function writeFixedString(buffer, offset, value, maxLen) {
  const str = Buffer.from(String(value || "").slice(0, maxLen - 1), "utf8");
  str.copy(buffer, offset);
  buffer[offset + Math.min(str.length, maxLen - 1)] = 0;
}

function readFixedString(buffer, offset, maxLen) {
  const slice = buffer.slice(offset, offset + maxLen);
  const nullIndex = slice.indexOf(0);
  const end = nullIndex === -1 ? maxLen : nullIndex;
  return slice.slice(0, end).toString("utf8");
}

function encodeMessage(msg) {
  const buffer = Buffer.alloc(MESSAGE_SIZE);

  buffer.writeInt32LE(safeInt(msg.type, 0), 0);
  buffer.writeInt32LE(safeInt(msg.from_id, 0), 4);
  buffer.writeInt32LE(safeInt(msg.to_id, 0), 8);
  buffer.writeInt32LE(safeInt(msg.room_id, -1), 12);

  writeFixedString(buffer, 16, msg.username, USERNAME_LEN);
  writeFixedString(buffer, 48, msg.phone, PHONE_LEN);
  writeFixedString(buffer, 68, msg.payload, PAYLOAD_LEN);

  return buffer;
}

function decodeMessage(buffer) {
  return {
    type: buffer.readInt32LE(0),
    from_id: buffer.readInt32LE(4),
    to_id: buffer.readInt32LE(8),
    room_id: buffer.readInt32LE(12),
    username: readFixedString(buffer, 16, USERNAME_LEN),
    phone: readFixedString(buffer, 48, PHONE_LEN),
    payload: readFixedString(buffer, 68, PAYLOAD_LEN),
  };
}

function mapFrontendToC(session, json) {
  const base = {
    from_id: session.userId || 0,
    to_id: 0,
    room_id: -1,
    username: "",
    phone: "",
    payload: "",
  };

  switch (json.action) {
    case "register":
      return {
        ...base,
        type: TYPES.MSG_REGISTER,
        username: json.username || "",
        phone: json.phone || "",
        payload: json.password || "",
      };

    case "login":
      return {
        ...base,
        type: TYPES.MSG_LOGIN,
        username: json.username || "",
        payload: json.password || "",
      };

    case "private_message":
      return {
        ...base,
        type: TYPES.MSG_PRIVATE,
        to_id: safeInt(json.to_id, 0),
        payload: json.text || "",
      };

    case "create_room":
      return {
        ...base,
        type: TYPES.MSG_ROOM_CREATE,
        payload: json.room_name || "",
      };

    case "join_room":
      return {
        ...base,
        type: TYPES.MSG_ROOM_JOIN,
        room_id: safeInt(json.room_id, -1),
        to_id: safeInt(json.user_id, 0),
      };

    case "room_message":
      return {
        ...base,
        type: TYPES.MSG_ROOM_MESSAGE,
        room_id: safeInt(json.room_id, -1),
        payload: json.text || "",
      };

    case "leave_room":
      return {
        ...base,
        type: TYPES.MSG_ROOM_LEAVE,
        room_id: safeInt(json.room_id, -1),
      };

    case "history_pm":
      return {
        ...base,
        type: TYPES.MSG_HISTORY_PRIVATE_REQUEST,
        to_id: safeInt(json.user_id, 0),
      };

    case "history_room":
      return {
        ...base,
        type: TYPES.MSG_HISTORY_ROOM_REQUEST,
        room_id: safeInt(json.room_id, -1),
      };

    case "list_users":
      return {
        ...base,
        type: TYPES.MSG_LIST_USERS_REQUEST,
      };

    case "list_rooms":
      return {
        ...base,
        type: TYPES.MSG_LIST_ROOMS_REQUEST,
      };

    case "list_members":
      return {
        ...base,
        type: TYPES.MSG_LIST_MEMBERS_REQUEST,
        room_id: safeInt(json.room_id, -1),
      };

    case "logout":
      return {
        ...base,
        type: TYPES.MSG_LOGOUT,
      };

    default:
      return null;
  }
}

function mapCToFrontend(session, msg) {
  if (msg.type === TYPES.MSG_SERVER_RESPONSE) {
    const lower = String(msg.payload || "").toLowerCase();

    if (
      lower.indexOf("login successful") !== -1 ||
      lower.indexOf("registration successful") !== -1
    ) {
      session.userId = msg.to_id;
      return {
        event: "auth_success",
        message: msg.payload,
        user_id: msg.to_id,
        room_id: msg.room_id,
      };
    }

    return {
      event: "server_response",
      message: msg.payload,
      user_id: msg.to_id,
      room_id: msg.room_id,
    };
  }

  if (msg.type === TYPES.MSG_PRIVATE) {
    return {
      event: "private_message",
      from_id: msg.from_id,
      to_id: msg.to_id,
      text: msg.payload,
    };
  }

  if (msg.type === TYPES.MSG_ROOM_MESSAGE) {
    return {
      event: "room_message",
      room_id: msg.room_id,
      from_id: msg.from_id,
      text: msg.payload,
    };
  }

  if (msg.type === TYPES.MSG_HISTORY_PRIVATE_RESPONSE) {
    return {
      event: "history_private_item",
      from_id: msg.from_id,
      to_id: msg.to_id,
      text: msg.payload,
    };
  }

  if (msg.type === TYPES.MSG_HISTORY_ROOM_RESPONSE) {
    return {
      event: "history_room_item",
      room_id: msg.room_id,
      from_id: msg.from_id,
      text: msg.payload,
    };
  }

  if (msg.type === TYPES.MSG_LIST_USERS_RESPONSE) {
    return {
      event: "list_user_item",
      user_id: msg.to_id,
      username: msg.username,
    };
  }

  if (msg.type === TYPES.MSG_LIST_ROOMS_RESPONSE) {
    return {
      event: "list_room_item",
      room_id: msg.room_id,
      room_name: msg.payload,
    };
  }

  if (msg.type === TYPES.MSG_LIST_MEMBERS_RESPONSE) {
    return {
      event: "list_member_item",
      room_id: msg.room_id,
      user_id: msg.to_id,
    };
  }

  return {
    event: "unknown",
    raw_type: msg.type,
  };
}

const wss = new WebSocket.Server({ port: WS_PORT });

wss.on("connection", function (ws) {
  console.log("WebSocket client connected");

  const session = {
    userId: null,
    tcpBuffer: Buffer.alloc(0),
    tcp: null,
  };

  const tcp = net.createConnection({ host: C_HOST, port: C_PORT }, function () {
    console.log("Connected to C backend");
    if (ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify({ event: "gateway_ready" }));
    }
  });

  session.tcp = tcp;

  tcp.on("data", function (chunk) {
    session.tcpBuffer = Buffer.concat([session.tcpBuffer, chunk]);

    while (session.tcpBuffer.length >= MESSAGE_SIZE) {
      const packet = session.tcpBuffer.slice(0, MESSAGE_SIZE);
      session.tcpBuffer = session.tcpBuffer.slice(MESSAGE_SIZE);

      const decoded = decodeMessage(packet);
      const out = mapCToFrontend(session, decoded);

      if (ws.readyState === WebSocket.OPEN) {
        ws.send(JSON.stringify(out));
      }
    }
  });

  tcp.on("error", function (err) {
    console.error("TCP error:", err.message);
    if (ws.readyState === WebSocket.OPEN) {
      ws.send(
        JSON.stringify({
          event: "gateway_error",
          message: "Backend TCP connection failed",
          details: err.message,
        })
      );
    }
  });

  tcp.on("close", function () {
    console.log("TCP closed");
    if (ws.readyState === WebSocket.OPEN) {
      ws.send(
        JSON.stringify({
          event: "backend_disconnected",
          message: "C backend disconnected",
        })
      );
    }
  });

  ws.on("message", function (raw) {
    let json;
    try {
      json = JSON.parse(raw.toString());
    } catch (err) {
      ws.send(JSON.stringify({ event: "gateway_error", message: "Invalid JSON" }));
      return;
    }

    const msg = mapFrontendToC(session, json);
    if (!msg) {
      ws.send(JSON.stringify({ event: "gateway_error", message: "Unknown action" }));
      return;
    }

    tcp.write(encodeMessage(msg));
  });

  ws.on("close", function () {
    console.log("WebSocket client disconnected");
    try {
      if (tcp && !tcp.destroyed) {
        tcp.end();
      }
    } catch (e) {}
  });

  ws.on("error", function (err) {
    console.error("WebSocket error:", err.message);
  });
});

console.log("Gateway running on ws://localhost:" + WS_PORT);

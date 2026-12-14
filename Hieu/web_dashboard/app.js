"use strict";
// ============================================================================
// Cấu hình BLE GATT UUIDs (Khớp 100% với ble_module.h trên Arduino Nano 33 BLE)
// ============================================================================
const BLE_CONFIG = {
     serviceUuid: "19b10000-e8f2-537e-4f6c-d104768a1214",
     envCharUuid: "19b10001-e8f2-537e-4f6c-d104768a1214",
     opticalCharUuid: "19b10002-e8f2-537e-4f6c-d104768a1214",
     systemCharUuid: "19b10003-e8f2-537e-4f6c-d104768a1214",
     commandCharUuid: "19b10004-e8f2-537e-4f6c-d104768a1214",
};

const CMD = {
     SET_ROOM_MODE: 0x01,
     SET_LIGHT_MODE: 0x02,
     SET_LIGHT_MANUAL: 0x03,
     RESET_ALARM: 0x04,
     SET_FAN_MODE: 0x05,
     REQUEST_SYNC: 0xff,
};

const LABELS = {
     roomMode: ["Bình thường", "An ninh (Đi vắng)", "Tiết kiệm điện"],
     weather: ["Ổn định", "Quang đãng", "Khả năng mưa"],
     comfort: ["Dễ chịu", "Hơi nóng", "Nóng bức", "Nguy hiểm nhiệt"],
     comfortClass: ["ok", "warn", "danger", "danger"],
     gesture: ["Không", "Vẫy LÊN ↑", "Vẫy XUỐNG ↓", "Vẫy TRÁI ←", "Vẫy PHẢI →"],
     alarm: [
          "An toàn",
          "Phát hiện tiếng động lạ / Kính vỡ!",
          "Phát hiện tiếng còi báo cháy!",
          "Nhiệt độ phòng vượt ngưỡng nguy hiểm!",
     ],
     sound: ["Bình thường", "Tiếng vỗ tay ", "Va đập lớn / Kính vỡ ", "Còi báo động "],
};

// ============================================================================
// Trạng thái kết nối & dữ liệu ứng dụng
// ============================================================================
let bleDevice = null;
let gattServer = null;
let envChar = null;
let opticalChar = null;
let systemChar = null;
let commandChar = null;

// Hàng đợi ghi BLE tuần tự để tránh lỗi "GATT operation already in progress"
let writeQueue = Promise.resolve();
let pwmDebounceTimer = null;

// Lưu lịch sử tối đa 60 mẫu cho biểu đồ & xuất CSV
const MAX_POINTS = 60;
const telemetryHistory = [];
let activeChartSeries = "temp"; // "temp" | "hum" | "press"

const currentState = {
     temp: null,
     hum: null,
     press: null,
     heatIndex: null,
     dewPoint: null,
     lux: null,
     lightPwm: 75,
     lightManual: false,
     lightOn: true,
     roomMode: 0,
     alarmState: 0,
     fanMode: 0,
     fanOn: false,
};

// Âm báo còi Web Audio API khi có báo động an ninh
let audioCtx = null;
let alarmBeepInterval = null;
let alarmMuted = false;

// ============================================================================
// Khởi tạo giao diện & Sự kiện
// ============================================================================
const $ = (id) => document.getElementById(id);

document.addEventListener("DOMContentLoaded", () => {
     if (!("bluetooth" in navigator)) {
         $("browserWarning").classList.remove("hidden");
     }

     // Chuyển đổi 2 mục chính (Giám sát / Điều khiển)
     document.querySelectorAll(".tab-btn").forEach((btn) => {
         btn.addEventListener("click", () => {
           document.querySelectorAll(".tab-btn").forEach((b) => b.classList.remove("active"));
           document.querySelectorAll(".tab-panel").forEach((p) => p.classList.remove("active"));
           btn.classList.add("active");
           $(`panel-${btn.dataset.tab}`).classList.add("active");
           if (btn.dataset.tab === "monitor") {
               drawChart();
           }
         });
     });
// Nút Kết nối / Ngắt kết nối BLE
$("btnConnect").addEventListener("click", async () => {
  if (bleDevice && bleDevice.gatt && bleDevice.gatt.connected) {
      bleDevice.gatt.disconnect();
  } else {
      await connectBle();
  }
});

// Chọn chuỗi biểu đồ
document.querySelectorAll(".seg-btn").forEach((btn) => {
  btn.addEventListener("click", () => {
      document.querySelectorAll(".seg-btn").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      activeChartSeries = btn.dataset.series;
      drawChart();
  });
});

$("btnClearChart").addEventListener("click", () => {
  telemetryHistory.length = 0;
  drawChart();
});

$("btnExportCsv").addEventListener("click", exportCsv);

// Điều khiển Chế độ phòng (FSM)
document.querySelectorAll(".mode-card").forEach((card) => {
  card.addEventListener("click", () => {
      const mode = Number(card.dataset.mode);
      sendCommand(CMD.SET_ROOM_MODE, mode, 0);
      addLog(`Gửi lệnh đổi chế độ phòng → ${LABELS.roomMode[mode]}`);
  });
});

// Điều khiển Đèn
$("btnLightAuto").addEventListener("click", () => {
  sendCommand(CMD.SET_LIGHT_MODE, 0, 0);
  addLog("Chuyển đèn sang chế độ Tự động theo cảm biến ánh sáng");
});

$("btnLightManual").addEventListener("click", () => {
  sendCommand(CMD.SET_LIGHT_MODE, 1, 0);
  addLog("Chuyển đèn sang chế độ Chỉnh thủ công");
});

$("btnLightOn").addEventListener("click", () => {
  const pwm = Number($("sliderPwm").value) || 75;
  sendCommand(CMD.SET_LIGHT_MANUAL, 1, pwm);
  addLog(`Bật đèn thủ công (PWM ${pwm}%)`);
});

$("btnLightOff").addEventListener("click", () => {
  const pwm = Number($("sliderPwm").value) || 0;
  sendCommand(CMD.SET_LIGHT_MANUAL, 0, pwm);
  addLog("Tắt đèn thủ công");
});

$("sliderPwm").addEventListener("input", (e) => {
  const pwm = Number(e.target.value);
  $("sliderPwmVal").textContent = `${pwm}%`;
  clearTimeout(pwmDebounceTimer);
  pwmDebounceTimer = setTimeout(() => {
      sendCommand(CMD.SET_LIGHT_MANUAL, pwm > 0 ? 1 : 0, pwm);
  }, 120);
});
  // Điều khiển Quạt / Điều hòa Hysteresis
  document.querySelectorAll(".fan-mode-btn").forEach((btn) => {
       btn.addEventListener("click", () => {
         const fanMode = Number(btn.dataset.fan);
         sendCommand(CMD.SET_FAN_MODE, fanMode, 0);
         const names = ["Tự động (Hysteresis)", "Bật cưỡng bức", "Tắt cưỡng bức"];
         addLog(`Chỉnh chế độ Quạt/ĐH → ${names[fanMode]}`);
       });
  });

  // Xóa cảnh báo an ninh
  const resetAlarmHandler = () => {
       alarmMuted = false;
       stopAlarmBeep();
       sendCommand(CMD.RESET_ALARM, 0, 0);
       addLog("Đã gửi lệnh xóa cảnh báo an ninh xuống mạch");
  };
  $("btnResetAlarm").addEventListener("click", resetAlarmHandler);
  $("btnBannerResetAlarm").addEventListener("click", resetAlarmHandler);

  $("btnMuteBeep").addEventListener("click", () => {
       alarmMuted = true;
       stopAlarmBeep();
  });

  $("btnClearLog").addEventListener("click", () => {
       $("eventLog").innerHTML = '<li class="log-empty">Đã xóa nhật ký sự kiện.</li>';
  });

  window.addEventListener("resize", drawChart);
  drawChart();
});
// ============================================================================
// Kết nối & Giao tiếp Web Bluetooth
// ============================================================================
async function connectBle() {
 if (!("bluetooth" in navigator)) {
     alert("Trình duyệt này không hỗ trợ Web Bluetooth. Vui lòng mở bằng Chrome hoặc Edge.");
     return;
 }

 try {
     setConnectionUi("connecting", "Đang tìm mạch...");

     bleDevice = await navigator.bluetooth.requestDevice({
       filters: [
            { services: [BLE_CONFIG.serviceUuid] },
            { namePrefix: "SmartRoom" },
       ],
       optionalServices: [BLE_CONFIG.serviceUuid],
     });

     bleDevice.addEventListener("gattserverdisconnected", onDisconnected);

     setConnectionUi("connecting", "Đang mở GATT...");
     gattServer = await bleDevice.gatt.connect();

     const service = await gattServer.getPrimaryService(BLE_CONFIG.serviceUuid);

     envChar = await service.getCharacteristic(BLE_CONFIG.envCharUuid);
     opticalChar = await service.getCharacteristic(BLE_CONFIG.opticalCharUuid);
     systemChar = await service.getCharacteristic(BLE_CONFIG.systemCharUuid);
     commandChar = await service.getCharacteristic(BLE_CONFIG.commandCharUuid);
    // Đăng ký nhận thông báo thời gian thực (BLE Notify)
    envChar.addEventListener("characteristicvaluechanged", (e) => parseEnvPacket(e.target.value));
    await envChar.startNotifications();

    opticalChar.addEventListener("characteristicvaluechanged", (e) => parseOpticalPacket(e.target.value));
    await opticalChar.startNotifications();

    systemChar.addEventListener("characteristicvaluechanged", (e) => parseSystemPacket(e.target.value));
    await systemChar.startNotifications();

    // Đọc giá trị khởi tạo ngay lập tức khi vừa kết nối
    const [envVal, optVal, sysVal] = await Promise.all([
        envChar.readValue(),
        opticalChar.readValue(),
        systemChar.readValue(),
    ]);
    parseEnvPacket(envVal);
    parseOpticalPacket(optVal);
    parseSystemPacket(sysVal);

    // Yêu cầu mạch đồng bộ mới nhất
    await sendCommand(CMD.REQUEST_SYNC, 0, 0);

    const devName = bleDevice.name || "SmartRoom-N1";
    setConnectionUi("connected", `Đã kết nối: ${devName}`);
    addLog(`Kết nối BLE thành công với thiết bị "${devName}"`);
} catch (err) {
    console.error("BLE Connection Error:", err);
    setConnectionUi("disconnected", "Chưa kết nối");
    if (err && err.name !== "NotFoundError") {
        addLog(`Lỗi kết nối BLE: ${err.message}`);
    }
}
}

function onDisconnected() {
    gattServer = null;
    envChar = null;
    opticalChar = null;
    systemChar = null;
    commandChar = null;
    stopAlarmBeep();
    setConnectionUi("disconnected", "Đã ngắt kết nối");
    addLog("Mất kết nối BLE với bo mạch.");
}

function setConnectionUi(state, label) {
    const badge = $("connBadge");
    badge.dataset.state = state;
    $("connText").textContent = label;

    const btn = $("btnConnect");
    if (state === "connected") {
        btn.textContent = "Ngắt kết nối";
        btn.className = "btn btn-danger";
        btn.disabled = false;
    } else if (state === "connecting") {
        btn.textContent = "Đang kết nối...";
        btn.className = "btn btn-primary";
        btn.disabled = true;
    } else {
        btn.textContent = "Kết nối BLE";
        btn.className = "btn btn-primary";
        btn.disabled = false;
    }
}
function sendCommand(cmdType, param1 = 0, param2 = 0) {
    if (!commandChar) {
        addLog("Chưa kết nối BLE — hãy bấm 'Kết nối BLE' trước khi điều khiển.");
        return Promise.resolve();
    }

    const payload = new Uint8Array([cmdType & 0xff, param1 & 0xff, param2 & 0xff]);

    writeQueue = writeQueue
        .then(async () => {
             if (!commandChar) return;
             if (typeof commandChar.writeValueWithoutResponse === "function") {
                 await commandChar.writeValueWithoutResponse(payload);
             } else {
                 await commandChar.writeValue(payload);
             }
        })
        .catch((err) => {
             console.warn("BLE Write error:", err);
             addLog(`Không gửi được lệnh BLE: ${err.message}`);
        });

    return writeQueue;
}

// ============================================================================
// Giải mã Gói tin Nhị phân Little-Endian từ Arduino Nano 33 BLE Sense
// ============================================================================

// Characteristic 1: 13 bytes
function parseEnvPacket(dataView) {
    if (!dataView || dataView.byteLength < 13) return;
const temp = dataView.getInt16(0, true) / 100.0;
const hum = dataView.getUint16(2, true) / 100.0;
const press = dataView.getUint16(4, true) / 10.0;
const heatIndex = dataView.getInt16(6, true) / 100.0;
const dewPoint = dataView.getInt16(8, true) / 100.0;
const pressSlope = dataView.getInt8(10) / 10.0;
const weatherTrend = dataView.getUint8(11);
const flags = dataView.getUint8(12);

const comfortLevel = flags & 0x03;
const fanOn = (flags & 0x10) !== 0;
const fanMode = (flags >> 5) & 0x03;

currentState.temp = temp;
currentState.hum = hum;
currentState.press = press;
currentState.heatIndex = heatIndex;
currentState.dewPoint = dewPoint;
currentState.fanOn = fanOn;
currentState.fanMode = fanMode;

$("valTemp").textContent = temp.toFixed(1);
$("valHum").textContent = hum.toFixed(1);
$("subHum").textContent =
 hum < 40 ? "Không khí hơi khô" : hum <= 70 ? "Độ ẩm phòng lý tưởng" : "Độ ẩm cao";

$("valHeatIndex").textContent = heatIndex.toFixed(1);
const comfortBadge = $("badgeComfort");
comfortBadge.textContent = LABELS.comfort[comfortLevel] || "Ổn định";
comfortBadge.className = `badge ${LABELS.comfortClass[comfortLevel] || "ok"}`;

$("valDewPoint").textContent = dewPoint.toFixed(1);
    $("valPressure").textContent = press.toFixed(1);
    $("valPressSlope").textContent = (pressSlope >= 0 ? "+" : "") + pressSlope.toFixed(1);

    const weatherBadge = $("badgeWeather");
    weatherBadge.textContent = LABELS.weather[weatherTrend] || "Ổn định";
    weatherBadge.className = `badge ${weatherTrend === 2 ? "warn" : "info"}`;

    const fanLabel = fanOn ? "ĐANG BẬT" : "ĐANG TẮT";
    $("quickFanState").textContent = fanLabel;
    const ctrlFan = $("ctrlFanBadge");
    ctrlFan.textContent = fanOn ? "Quạt: BẬT" : "Quạt: TẮT";
    ctrlFan.className = `badge ${fanOn ? "info" : ""}`;

    document.querySelectorAll(".fan-mode-btn").forEach((btn) => {
        btn.classList.toggle("active-choice", Number(btn.dataset.fan) === fanMode);
    });

    // Đẩy điểm mới vào biểu đồ thời gian thực
    telemetryHistory.push({
        time: new Date(),
        temp,
        hum,
        press,
        heatIndex,
        dewPoint,
        lux: currentState.lux ?? 0,
    });
    if (telemetryHistory.length > MAX_POINTS) {
        telemetryHistory.shift();
    }
    drawChart();
}
// Characteristic 2: 6 bytes
function parseOpticalPacket(dataView) {
 if (!dataView || dataView.byteLength < 6) return;

 const lux = dataView.getUint16(0, true);
 const pwm = dataView.getUint8(2);
 const isManual = dataView.getUint8(3) === 1;
 const isOn = dataView.getUint8(4) === 1;
 const gesture = dataView.getUint8(5);

 currentState.lux = lux;
 currentState.lightPwm = pwm;
 currentState.lightManual = isManual;
 currentState.lightOn = isOn;

 $("valLux").textContent = lux;
 $("valLightPwm").textContent = `${pwm}%`;
 $("valLightState").textContent = isOn ? "Đang bật" : "Đang tắt";

 const modeText = isManual ? "Thủ công" : "Tự động";
 const b1 = $("badgeLightMode");
 b1.textContent = modeText;
 b1.className = `badge ${isManual ? "warn" : "info"}`;

 const b2 = $("ctrlLightBadge");
 b2.textContent = `${modeText} • ${isOn ? `${pwm}%` : "Tắt"}`;
 b2.className = `badge ${isOn ? "ok" : ""}`;

 $("btnLightAuto").classList.toggle("active-choice", !isManual);
 $("btnLightManual").classList.toggle("active-choice", isManual);

 if (gesture > 0 && gesture < LABELS.gesture.length) {
  const gText = LABELS.gesture[gesture];
        $("valLastGesture").textContent = gText;
        addLog(`Cảm biến quang học nhận cử chỉ: ${gText}`);
    }
}

// Characteristic 3: 8 bytes
function parseSystemPacket(dataView) {
    if (!dataView || dataView.byteLength < 8) return;

    const roomMode = dataView.getUint8(0);
    const alarmState = dataView.getUint8(1);
    const soundEvent = dataView.getUint8(2);
    const soundLevel = dataView.getUint8(3);
    const uptimeSec = dataView.getUint32(4, true);

    const prevMode = currentState.roomMode;
    const prevAlarm = currentState.alarmState;

    currentState.roomMode = roomMode;
    currentState.alarmState = alarmState;

    const modeLabel = LABELS.roomMode[roomMode] || "Bình thường";
    $("quickRoomMode").textContent = modeLabel;
    $("quickUptime").textContent = formatUptime(uptimeSec);

    document.querySelectorAll(".mode-card").forEach((card) => {
        card.classList.toggle("active", Number(card.dataset.mode) === roomMode);
    });

    if (prevMode !== roomMode && uptimeSec > 1) {
        addLog(`Chế độ phòng hiện tại: ${modeLabel}`);
    }
// Mức âm thanh & sự kiện âm thanh
$("barSoundLevel").style.width = `${Math.min(100, soundLevel)}%`;
$("valSoundPct").textContent = `${soundLevel}%`;

if (soundEvent > 0 && soundEvent < LABELS.sound.length) {
    const sText = LABELS.sound[soundEvent];
    $("valLastSound").textContent = sText;
    addLog(`Phát hiện sự kiện âm thanh: ${sText} (mức ${soundLevel}%)`);
}

// Xử lý cảnh báo an ninh
const alarmBanner = $("alarmBanner");
const ctrlAlarm = $("ctrlAlarmStatus");

if (alarmState > 0) {
    const desc = LABELS.alarm[alarmState] || "Phát hiện bất thường trong phòng!";
    $("alarmDesc").textContent = desc;
    alarmBanner.classList.remove("hidden");
    ctrlAlarm.textContent = desc;
    ctrlAlarm.className = "danger-text";

    if (prevAlarm !== alarmState) {
        alarmMuted = false;
        addLog(` CẢNH BÁO: ${desc}`);
    }
    if (!alarmMuted) {
        startAlarmBeep();
    }
} else {
    alarmBanner.classList.add("hidden");
    ctrlAlarm.textContent = "An toàn";
    ctrlAlarm.className = "safe-text";
    stopAlarmBeep();
    }
}

// ============================================================================
// Vẽ Biểu đồ Thời gian thực bằng HTML5 Canvas (Hoạt động 100% Offline)
// ============================================================================
function drawChart() {
    const canvas = $("telemetryChart");
    if (!canvas) return;
    const rect = canvas.parentElement.getBoundingClientRect();
    if (rect.width <= 0 || rect.height <= 0) return;

    const dpr = window.devicePixelRatio || 1;
    canvas.width = Math.floor(rect.width * dpr);
    canvas.height = Math.floor(rect.height * dpr);

    const ctx = canvas.getContext("2d");
    ctx.scale(dpr, dpr);

    const W = rect.width;
    const H = rect.height;
    ctx.clearRect(0, 0, W, H);

    let lines = [];
    if (activeChartSeries === "temp") {
        lines = [
             { key: "temp", label: "Nhiệt độ (°C)", color: "#2563eb" },
             { key: "heatIndex", label: "Heat Index (°C)", color: "#dc2626" },
        ];
    } else if (activeChartSeries === "hum") {
        lines = [{ key: "hum", label: "Độ ẩm (%RH)", color: "#0891b2" }];
    } else {
        lines = [
          { key: "press", label: "Áp suất (hPa)", color: "#7c3aed" },
          { key: "lux", label: "Ánh sáng (lux)", color: "#d97706" },
     ];
 }

 $("chartLegend").innerHTML = lines
     .map(
          (l) =>
      `<span class="legend-item"><span class="legend-swatch" style="background:${l.color}"></span>${l.label}</span>`
     )
     .join("");

 if (telemetryHistory.length < 2) {
     ctx.fillStyle = "#94a3b8";
     ctx.font = "13px sans-serif";
     ctx.textAlign = "center";
     ctx.fillText(
          "Đang chờ tối thiểu 2 gói dữ liệu BLE từ mạch để vẽ đường biến thiên...",
          W / 2,
          H / 2
     );
     return;
 }

 const pad = { top: 16, right: 18, bottom: 26, left: 48 };
 const plotW = W - pad.left - pad.right;
 const plotH = H - pad.top - pad.bottom;

 let allVals = [];
 lines.forEach((l) => {
     telemetryHistory.forEach((pt) => {
          if (typeof pt[l.key] === "number") allVals.push(pt[l.key]);
    });
});

let minV = Math.min(...allVals);
let maxV = Math.max(...allVals);
if (maxV - minV < 2) {
    minV -= 1;
    maxV += 1;
} else {
    const margin = (maxV - minV) * 0.12;
    minV -= margin;
    maxV += margin;
}

// Lưới ngang
ctx.strokeStyle = "#e2e8f0";
ctx.lineWidth = 1;
ctx.fillStyle = "#64748b";
ctx.font = "11px sans-serif";
ctx.textAlign = "right";

const steps = 4;
for (let i = 0; i <= steps; i++) {
    const y = pad.top + (plotH * i) / steps;
    const val = maxV - ((maxV - minV) * i) / steps;
    ctx.beginPath();
    ctx.moveTo(pad.left, y);
    ctx.lineTo(pad.left + plotW, y);
    ctx.stroke();
    ctx.fillText(val.toFixed(1), pad.left - 6, y + 4);
}

// Nhãn thời gian trục hoành
    ctx.textAlign = "center";
    const firstTime = formatClock(telemetryHistory[0].time);
    const lastTime = formatClock(telemetryHistory[telemetryHistory.length - 1].time);
    ctx.fillText(firstTime, pad.left + 24, H - 6);
    ctx.fillText(lastTime, pad.left + plotW - 24, H - 6);

    // Vẽ từng đường dữ liệu
    lines.forEach((line) => {
      ctx.strokeStyle = line.color;
      ctx.lineWidth = 2.2;
      ctx.beginPath();

      telemetryHistory.forEach((pt, idx) => {
          const x = pad.left + (plotW * idx) / (telemetryHistory.length - 1);
          const y = pad.top + plotH - ((pt[line.key] - minV) / (maxV - minV)) * plotH;
          if (idx === 0) ctx.moveTo(x, y);
          else ctx.lineTo(x, y);
      });
      ctx.stroke();
    });
}

// ============================================================================
// Tiện ích Nhật ký, Âm báo & Xuất dữ liệu CSV cho báo cáo
// ============================================================================
function addLog(message) {
    const list = $("eventLog");
    const emptyItem = list.querySelector(".log-empty");
    if (emptyItem) emptyItem.remove();

    const li = document.createElement("li");
 li.innerHTML = `<span class="log-time">[${formatClock(new Date())}]</span><span>${escapeHtml(message)}</span>`;
    list.prepend(li);

    while (list.children.length > 40) {
        list.removeChild(list.lastElementChild);
    }
}

function exportCsv() {
    if (telemetryHistory.length === 0) {
        alert("Chưa có dữ liệu cảm biến để xuất CSV.");
        return;
    }

 const header = "Time,Temperature_C,Humidity_Pct,Pressure_hPa,HeatIndex_C,DewPoint_C,Ambient_Lux\n";
    const rows = telemetryHistory
        .map((r) =>
            [
                r.time.toISOString(),
                r.temp.toFixed(2),
                r.hum.toFixed(2),
                r.press.toFixed(1),
                r.heatIndex.toFixed(2),
                r.dewPoint.toFixed(2),
                r.lux,
            ].join(",")
        )
        .join("\n");

    const blob = new Blob([header + rows], { type: "text/csv;charset=utf-8;" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = `smart_room_telemetry_${Date.now()}.csv`;
    a.click();
    URL.revokeObjectURL(url);
}

function startAlarmBeep() {
    if (alarmBeepInterval) return;
    const playTone = () => {
         try {
             if (!audioCtx) {
                 const AudioContextCls = window.AudioContext || window.webkitAudioContext;
                 if (!AudioContextCls) return;
                 audioCtx = new AudioContextCls();
             }
             if (audioCtx.state === "suspended") audioCtx.resume();

             const osc = audioCtx.createOscillator();
             const gain = audioCtx.createGain();
             osc.type = "sine";
             osc.frequency.value = 880;
             gain.gain.value = 0.12;
             osc.connect(gain);
             gain.connect(audioCtx.destination);
             osc.start();
             osc.stop(audioCtx.currentTime + 0.18);
         } catch (_) {
             // Trình duyệt có thể chặn tự phát âm thanh nếu người dùng chưa click
         }
    };
    playTone();
    alarmBeepInterval = setInterval(playTone, 900);
}
function stopAlarmBeep() {
    if (alarmBeepInterval) {
         clearInterval(alarmBeepInterval);
         alarmBeepInterval = null;
    }
}

function formatUptime(totalSec) {
    const h = String(Math.floor(totalSec / 3600)).padStart(2, "0");
    const m = String(Math.floor((totalSec % 3600) / 60)).padStart(2, "0");
    const s = String(totalSec % 60).padStart(2, "0");
    return `${h}:${m}:${s}`;
}

function formatClock(dateObj) {
    return dateObj.toTimeString().slice(0, 8);
}

function escapeHtml(str) {
    return String(str).replace(/[&<>"']/g, (ch) =>
         ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[ch])
    );
}

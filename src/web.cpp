// Configuration page and firmware update over HTTP. There is no password, by
// the owner's choice: use only on a trusted network.
#include "web.h"

#include <Update.h>

#include "config.h"
#include "settings.h"

static bool updateStarted = false;
static bool restartPending = false;

bool sameOrigin(WebServer &server) {
  const String origin = server.header("Origin");
  return !origin.length() || origin == "http://" + server.hostHeader();
}

static String escapeHtml(const String &raw) {
  String out;
  for (size_t i = 0; i < raw.length(); i++) {
    switch (raw[i]) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      default: out += raw[i];
    }
  }
  return out;
}

static String field(const char *label, const char *name, const String &value,
                    const char *type = "text", const char *extra = "") {
  return String("<label>") + label + "<input name=\"" + name + "\" type=\"" +
         type + "\" value=\"" + escapeHtml(value) + "\" " + extra +
         "></label>";
}

static const char kHead[] =
    "<!doctype html><meta charset=utf-8><title>tune-display</title>"
    "<meta name=viewport content=\"width=device-width,initial-scale=1\">"
    "<style>body{font:16px system-ui;max-width:26rem;margin:2rem auto;"
    "padding:0 1rem;background:#111;color:#eee}label{display:block;"
    "margin:.8rem 0}input,select{display:block;width:100%;box-sizing:border-box;"
    "padding:.5rem;margin-top:.25rem}button{padding:.6rem 1.2rem;margin-top:1rem}"
    "h2{margin-top:2rem;font-size:1.1rem}</style>";

static void sendPage(WebServer &server, const String &networks) {
  const Settings &s = settings();
  char color[8];
  snprintf(color, sizeof(color), "#%02x%02x%02x", s.red, s.green, s.blue);

  String page = kHead;
  page += "<h1>tune-display</h1><p>Firmware " FIRMWARE_VERSION "</p>";
  page += "<form method=post action=/settings><h2>Rede</h2>";
  page += field("Rede Wi-Fi (2,4 GHz)", "ssid", s.ssid, "text", "list=nets");
  page += "<datalist id=nets>" + networks + "</datalist>";
  page += field("Senha (vazio mantém a atual)", "password", "", "password");
  // Reveals only what is being typed; the saved password is never sent here.
  page +=
      "<label><input type=checkbox style=display:inline;width:auto "
      "onclick=\"this.form.password.type=this.checked?'text':'password'\"> "
      "Mostrar senha</label>";
  page += field("Nome na rede (.local)", "name", s.name);
  page += field("IP fixo (vazio usa DHCP)", "ip", s.ip);
  page += field("Roteador", "gateway", s.gateway);
  page += field("Máscara", "subnet", s.subnet);
  page += field("DNS", "dns", s.dns);
  page += "<h2>Painel</h2>";
  page += field("Brilho (%)", "brightness", String(s.brightness), "number",
                "min=1 max=50");
  page += String("<label><input type=checkbox style=display:inline;width:auto "
                 "name=idledim value=1") +
          (s.idleDim ? " checked" : "") + "> Reduzir brilho quando ocioso</label>";
  page += field("Brilho ocioso (%)", "idlelevel", String(s.idleBrightness),
                "number", "min=1 max=50");
  page += field("Apagar imagem sem duração após (minutos, 0 = nunca)", "expire",
                String(s.expireMinutes), "number", "min=0 max=240");
  page += "<label>Rotação<select name=rotation>";
  for (int turn = 0; turn < 4; turn++) {
    page += "<option value=" + String(turn) +
            (turn == s.rotation ? " selected>" : ">") + String(turn * 90) +
            "°</option>";
  }
  page += "</select></label>";
  page += field("Cor do relógio", "color", color, "color");
  page += field("Fuso (formato POSIX)", "timezone", s.timezone, "text",
                "list=zones");
  page +=
      "<datalist id=zones><option value=\"&lt;-03&gt;3\">São Paulo</option>"
      "<option value=\"&lt;-04&gt;4\">Manaus</option>"
      "<option value=\"&lt;-05&gt;5\">Rio Branco</option>"
      "<option value=\"&lt;-02&gt;2\">Fernando de Noronha</option>"
      "<option value=UTC0>UTC</option></datalist>";
  page += field("Ícone ao ligar (segundos)", "splash", String(s.splashSeconds),
                "number", "min=0 max=30");
  page += "<button>Salvar e reiniciar</button></form>";
  page +=
      "<h2>Atualizar firmware</h2><form method=post action=/update "
      "enctype=multipart/form-data><label>Arquivo firmware.bin<input type=file "
      "name=firmware accept=.bin required></label><button>Enviar</button></form>";
  server.send(200, "text/html; charset=utf-8", page);
}

static void sendMessage(WebServer &server, int code, const char *message) {
  String page = kHead;
  page += "<p>";
  page += message;
  page += "</p><p><a href=/ style=color:#9cf>Voltar</a></p>";
  server.send(code, "text/html; charset=utf-8", page);
}

static uint8_t clamped(WebServer &server, const char *name, int low, int high,
                       uint8_t fallback) {
  const String raw = server.arg(name);
  if (!raw.length()) return fallback;
  return constrain(raw.toInt(), low, high);
}

static void saveSettings(WebServer &server) {
  if (!sameOrigin(server)) {
    sendMessage(server, 403, "Pedido recusado: veio de outra página.");
    return;
  }
  Settings &s = settings();
  const String ssid = server.arg("ssid");
  const String password = server.arg("password");
  // An empty password keeps the saved one only for the same network.
  if (ssid.length()) {
    if (password.length() || ssid != s.ssid) s.password = password;
    s.ssid = ssid;
  }
  s.name = cleanHostName(server.arg("name"));
  s.ip = server.arg("ip");
  s.gateway = server.arg("gateway");
  s.subnet = server.arg("subnet");
  s.dns = server.arg("dns");
  if (server.arg("timezone").length()) s.timezone = server.arg("timezone");
  s.brightness = clamped(server, "brightness", 1, MAX_BRIGHTNESS, s.brightness);
  s.rotation = clamped(server, "rotation", 0, 3, s.rotation);
  s.splashSeconds = clamped(server, "splash", 0, 30, s.splashSeconds);
  s.idleDim = server.arg("idledim") == "1";  // unchecked boxes are not sent
  s.idleBrightness =
      clamped(server, "idlelevel", 1, MAX_BRIGHTNESS, s.idleBrightness);
  s.expireMinutes = clamped(server, "expire", 0, 240, s.expireMinutes);
  const String color = server.arg("color");  // #rrggbb
  if (color.length() == 7) {
    const long rgb = strtol(color.c_str() + 1, nullptr, 16);
    s.red = rgb >> 16;
    s.green = rgb >> 8;
    s.blue = rgb;
  }
  settingsSave();
  sendMessage(server, 200, "Salvo. O painel está reiniciando.");
  restartPending = true;
}

static void receiveFirmware(WebServer &server) {
  if (!server.header("Content-Type").startsWith("multipart/")) return;
  HTTPUpload &part = server.upload();
  if (part.name != "firmware") return;
  if (part.status == UPLOAD_FILE_START) {
    updateStarted = sameOrigin(server) && Update.begin(UPDATE_SIZE_UNKNOWN);
  } else if (part.status == UPLOAD_FILE_WRITE && updateStarted) {
    // A short write leaves an error behind that end() reports.
    Update.write(part.buf, part.currentSize);
  } else if (part.status == UPLOAD_FILE_ABORTED && updateStarted) {
    Update.abort();
    updateStarted = false;
  }
}

// The new image becomes the boot partition only when it verifies.
static void finishFirmware(WebServer &server) {
  const bool started = updateStarted;
  updateStarted = false;
  if (!sameOrigin(server)) {
    sendMessage(server, 403, "Pedido recusado: veio de outra página.");
    return;
  }
  if (!started || !Update.end(true)) {
    sendMessage(server, 400, "Falha: envie o arquivo firmware.bin.");
    return;
  }
  sendMessage(server, 200, "Firmware instalado. O painel está reiniciando.");
  restartPending = true;
}

void webRegister(WebServer &server, bool setupMode, const String &networks) {
  static String options;
  options = networks;
  server.on("/", HTTP_GET, [&server] { sendPage(server, options); });
  server.on("/settings", HTTP_POST, [&server] { saveSettings(server); });
  server.on(
      "/update", HTTP_POST, [&server] { finishFirmware(server); },
      [&server] { receiveFirmware(server); });
  if (setupMode) {
    server.onNotFound([&server] {
      server.sendHeader("Location", "http://192.168.4.1/");
      server.send(302, "text/plain", "");
    });
  }
}

bool webRestartPending() { return restartPending; }

// Configuration page and firmware update over HTTP, behind a password (user
// "admin"). The image API stays open for Tuneshine clients.
#include "web.h"

#include <Update.h>
#include <WiFi.h>

#include "cloud.h"
#include "config.h"
#include "settings.h"

static bool updateStarted = false;
static bool restartPending = false;
static bool openPage = false;  // setup mode entered with the BOOT button

// Browsers are challenged with Digest; curl may send Basic (-u admin:...).
static bool passwordOk(WebServer &server) {
  const String &password = settings().adminPassword;
  return openPage || (password.length() &&
                      server.authenticate("admin", password.c_str()));
}

static bool authorized(WebServer &server) {
  if (passwordOk(server)) return true;
  server.requestAuthentication(DIGEST_AUTH, "tune-display");
  return false;
}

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

static String checkbox(const char *label, const char *name, bool on) {
  return String("<label class=check><input type=checkbox value=1 name=") + name +
         (on ? " checked" : "") + "> " + label + "</label>";
}

static String option(int value, int selected, const char *label) {
  return "<option value=" + String(value) +
         (value == selected ? " selected>" : ">") + label + "</option>";
}

// Reveals only what is being typed; saved secrets are never sent to the page.
static const char kReveal[] =
    "<label class=check><input type=checkbox onclick=\"for(const i of "
    "this.form.querySelectorAll('[data-secret]'))i.type=this.checked?'text':"
    "'password'\"> Mostrar o que digito</label>";

static const char kHead[] =
    "<!doctype html><html lang=pt-BR><meta charset=utf-8><title>tune-display"
    "</title><meta name=viewport content=\"width=device-width,initial-scale=1\">"
    "<style>:root{color-scheme:dark}body{font:16px/1.45 system-ui;margin:0 auto;"
    "max-width:30rem;padding:1.25rem 1rem 3rem;background:#14100f;color:#f3ebe3}"
    "h1{font-size:1.4rem;margin:0}header p,small{color:#b7a99f;margin:.2rem 0}"
    "section{background:#211a18;border:1px solid #3a2e2a;border-radius:.9rem;"
    "padding:1rem;margin-top:1rem}h2{font-size:1rem;margin:0 0 .5rem;"
    "color:#f0c84a}label{display:block;margin:.7rem 0 0}input,select{display:"
    "block;width:100%;box-sizing:border-box;padding:.6rem;margin-top:.25rem;"
    "border-radius:.5rem;border:1px solid #4a3b35;background:#14100f;"
    "color:inherit;font:inherit}.check{display:flex;gap:.5rem;align-items:center}"
    ".check input{width:auto;margin:0}input[type=color]{height:2.6rem;padding:.2rem}"
    "button{font:inherit;font-weight:600;padding:.75rem 1rem;border:0;"
    "border-radius:.6rem;background:#e5846a;color:#1b1210;margin-top:1rem;"
    "width:100%}button.quiet{background:#3a2e2a;color:#f3ebe3}a{color:#9cc9ff}"
    ".status{display:inline-block;padding:.2rem .6rem;border-radius:1rem;"
    "background:#2d2421}</style>";

static void sendMessage(WebServer &server, int code, const char *message,
                        bool refresh = false) {
  String page = kHead;
  if (refresh) page += "<meta http-equiv=refresh content=\"6;url=/\">";
  page += "<section><p>";
  page += message;
  page += "</p><p><a href=/>Voltar</a></p></section>";
  server.send(code, "text/html; charset=utf-8", page);
}

// Sent in pieces, to avoid one large string in the RAM that TLS needs.
static void sendPage(WebServer &server, const String &networks) {
  const Settings &s = settings();
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html; charset=utf-8", "");
  server.sendContent(kHead);
  String part = "<header><h1>tune-display</h1><p>Firmware " FIRMWARE_VERSION;
  if (WiFi.status() == WL_CONNECTED) {
    part += " · " + WiFi.localIP().toString() + " · sinal " +
            String(WiFi.RSSI()) + " dBm";
  }
  part += "</p></header>";

  // Until a password exists, the page offers nothing else.
  if (!s.adminPassword.length() && !openPage) {
    part +=
        "<form method=post action=/password><section><h2>Crie a senha desta "
        "página</h2><small>Usuário <b>admin</b>. Ela protege as configurações e "
        "a atualização. O envio de capas continua aberto.</small>";
    part += field("Senha (mínimo de 6 caracteres)", "admin", "", "password",
                  "data-secret minlength=6 required");
    part += kReveal;
    part += "<button>Criar senha</button></section></form>";
    server.sendContent(part);
    server.sendContent("");
    return;
  }

  part += "<form method=post action=/settings><section><h2>Nuvem (TuneTrail)</h2>";
  part += "<span class=status>" + escapeHtml(cloudStatus()) + "</span>";
  part += checkbox("Buscar o que está tocando", "cloud", s.cloud);
  part += field("Servidor", "server", s.server, "text",
                "placeholder=https://musica.exemplo.com autocapitalize=off");
  part += field("Perfil", "profile", s.profile, "text", "autocapitalize=off");
  part += field(s.token.length() ? "Chave (salva; vazio mantém)"
                                 : "Chave (vazio se o perfil é público)",
                "token", "", "password", "data-secret autocomplete=new-password");
  if (s.token.length()) part += checkbox("Apagar a chave salva", "notoken", false);
  server.sendContent(part);

  part = "<label>Atualização<select name=transport>";
  part += option(CLOUD_AUTO, s.transport, "Automática: SSE, ou consulta se cair");
  part += option(CLOUD_SSE, s.transport, "Só SSE");
  part += option(CLOUD_POLL, s.transport, "Só consulta");
  part += "</select></label>";
  part += field("Intervalo da consulta (segundos)", "interval",
                String(s.interval), "number", "min=3 max=60");
  part += "</section><section><h2>Painel</h2>";
  part += field("Brilho com capa (%)", "brightness", String(s.brightness),
                "number", "min=1 max=50");
  part += checkbox("Reduzir o brilho quando ocioso", "idledim", s.idleDim);
  part += field("Brilho ocioso (%)", "idlelevel", String(s.idleBrightness),
                "number", "min=1 max=50");
  part += field("Apagar capa enviada sem duração após (min, 0 = nunca)",
                "expire", String(s.expireMinutes), "number", "min=0 max=240");
  server.sendContent(part);

  char color[8];
  snprintf(color, sizeof(color), "#%02x%02x%02x", s.red, s.green, s.blue);
  part = field("Cor do relógio", "color", color, "color");
  part += field("Fuso (formato POSIX)", "timezone", s.timezone, "text",
                "list=zones");
  part +=
      "<datalist id=zones><option value=\"&lt;-03&gt;3\">São Paulo</option>"
      "<option value=\"&lt;-04&gt;4\">Manaus</option>"
      "<option value=\"&lt;-05&gt;5\">Rio Branco</option>"
      "<option value=\"&lt;-02&gt;2\">Fernando de Noronha</option>"
      "<option value=UTC0>UTC</option></datalist>";
  part += field("Ícone ao ligar (segundos)", "splash", String(s.splashSeconds),
                "number", "min=0 max=30");
  part += "<label>Rotação<select name=rotation>";
  part += option(0, s.rotation, "0°") + option(1, s.rotation, "90°") +
          option(2, s.rotation, "180°") + option(3, s.rotation, "270°");
  part += "</select></label></section><section><h2>Rede</h2>";
  part += field("Rede Wi-Fi (2,4 GHz)", "ssid", s.ssid, "text", "list=nets");
  part += "<datalist id=nets>";
  server.sendContent(part);
  if (networks.length()) server.sendContent(networks);

  part = "</datalist>";
  part += field("Senha do Wi-Fi (vazio mantém)", "password", "", "password",
                "data-secret autocomplete=new-password");
  part += field("Nome na rede (.local)", "name", s.name);
  part += field("IP fixo (vazio usa DHCP)", "ip", s.ip);
  part += field("Roteador", "gateway", s.gateway);
  part += field("Máscara", "subnet", s.subnet);
  part += field("DNS", "dns", s.dns);
  part += "</section><section><h2>Senha da página</h2>";
  part += field("Nova senha (vazio mantém)", "admin", "", "password",
                "data-secret minlength=6 autocomplete=new-password");
  part += kReveal;
  part += "<button>Salvar e reiniciar</button></section></form>";
  server.sendContent(part);

  server.sendContent(
      "<form method=post action=/cloud/test><button class=quiet>Testar a "
      "conexão salva</button></form><section><h2>Atualizar firmware</h2><form "
      "method=post action=/update enctype=multipart/form-data><label>Arquivo "
      "firmware.bin<input type=file name=firmware accept=.bin required></label>"
      "<button class=quiet>Enviar</button></form></section>");
  server.sendContent("");
}

static uint8_t clamped(WebServer &server, const char *name, int low, int high,
                       uint8_t fallback) {
  const String raw = server.arg(name);
  if (!raw.length()) return fallback;
  return constrain(raw.toInt(), low, high);
}

// Trims what people type. The scheme is never guessed: a wrong guess would send
// the key unencrypted.
static String serverAddress(String raw) {
  raw.trim();
  while (raw.endsWith("/")) raw.remove(raw.length() - 1);
  return raw;
}

static bool setPassword(const String &password) {
  if (password.length() < MIN_PASSWORD_LENGTH) return false;
  settings().adminPassword = password;
  return true;
}

// First use only: chooses the password.
static void savePassword(WebServer &server) {
  if (!sameOrigin(server) || settings().adminPassword.length() ||
      !setPassword(server.arg("admin"))) {
    sendMessage(server, 400, "A senha precisa ter pelo menos 6 caracteres.");
    return;
  }
  settingsSave();
  sendMessage(server, 200, "Senha criada. Entre com o usuário admin.", true);
}

static void saveSettings(WebServer &server) {
  if (!sameOrigin(server)) {
    sendMessage(server, 403, "Pedido recusado: veio de outra página.");
    return;
  }
  Settings &s = settings();
  if (server.arg("admin").length() && !setPassword(server.arg("admin"))) {
    sendMessage(server, 400, "A senha precisa ter pelo menos 6 caracteres.");
    return;
  }
  const String address = serverAddress(server.arg("server"));
  if (address.length() && !address.startsWith("http://") &&
      !address.startsWith("https://")) {
    sendMessage(server, 400, "O servidor precisa começar com http:// ou https://.");
    return;
  }
  const String ssid = server.arg("ssid");
  const String password = server.arg("password");
  // An empty password keeps the saved one only for the same network.
  if (ssid.length()) {
    if (password.length() || ssid != s.ssid) s.password = password;
    s.ssid = ssid;
  }
  // The same rule for the key: it must never reach a different server.
  const String token = server.arg("token");
  if (token.length() || address != s.server || server.arg("notoken") == "1") {
    s.token = token;
  }
  s.server = address;
  s.profile = server.arg("profile");
  s.profile.trim();
  s.cloud = server.arg("cloud") == "1";  // unchecked boxes are not sent
  s.transport = clamped(server, "transport", 0, 2, s.transport);
  s.interval = clamped(server, "interval", 3, 60, s.interval);
  s.name = cleanHostName(server.arg("name"));
  s.ip = server.arg("ip");
  s.gateway = server.arg("gateway");
  s.subnet = server.arg("subnet");
  s.dns = server.arg("dns");
  if (server.arg("timezone").length()) s.timezone = server.arg("timezone");
  s.brightness = clamped(server, "brightness", 1, MAX_BRIGHTNESS, s.brightness);
  s.rotation = clamped(server, "rotation", 0, 3, s.rotation);
  s.splashSeconds = clamped(server, "splash", 0, 30, s.splashSeconds);
  s.idleDim = server.arg("idledim") == "1";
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
  sendMessage(server, 200, "Salvo. O painel está reiniciando.", true);
  restartPending = true;
}

static void receiveFirmware(WebServer &server) {
  if (!server.header("Content-Type").startsWith("multipart/")) return;
  HTTPUpload &part = server.upload();
  if (part.name != "firmware") return;
  if (part.status == UPLOAD_FILE_START) {
    updateStarted = sameOrigin(server) && passwordOk(server) &&
                    Update.begin(UPDATE_SIZE_UNKNOWN);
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
  if (!authorized(server)) return;
  if (!sameOrigin(server)) {
    sendMessage(server, 403, "Pedido recusado: veio de outra página.");
    return;
  }
  if (!started || !Update.end(true)) {
    sendMessage(server, 400, "Falha: envie o arquivo firmware.bin.");
    return;
  }
  sendMessage(server, 200, "Firmware instalado. O painel está reiniciando.",
              true);
  restartPending = true;
}

void webRegister(WebServer &server, bool setupMode, const String &networks,
                 bool openAccess) {
  static String options;
  options = networks;
  openPage = openAccess;
  server.on("/", HTTP_GET, [&server] {
    // Without a password only the form that creates one is shown.
    if (settings().adminPassword.length() && !authorized(server)) return;
    sendPage(server, options);
  });
  server.on("/password", HTTP_POST, [&server] { savePassword(server); });
  server.on("/settings", HTTP_POST, [&server] {
    if (authorized(server)) saveSettings(server);
  });
  server.on("/cloud/test", HTTP_POST, [&server] {
    if (!authorized(server)) return;
    if (!sameOrigin(server)) {
      sendMessage(server, 403, "Pedido recusado: veio de outra página.");
      return;
    }
    cloudRetry();
    sendMessage(server, 200, "Testando. O resultado aparece na página em alguns segundos.", true);
  });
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

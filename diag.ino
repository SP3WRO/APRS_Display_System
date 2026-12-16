// --- CZARNA SKRZYNKA RESTARTÓW ---
// Zapamiętuje, co urządzenie robiło w chwili restartu z błędem (spadek napięcia,
// błąd programu, watchdog): ślad bieżącej czynności w pamięci RTC (przetrwa restart,
// jeśli napięcie nie spadło do zera) oraz fazę pracy i czas działania w NVS.

#define RTC_DIAG_MAGIC 0xA5D1A6C3u
RTC_NOINIT_ATTR uint32_t rtcDiagMagic;
RTC_NOINIT_ATTR uint8_t rtcActivity;

String lastResetInfo = "";
uint32_t brownoutCount = 0;
uint32_t bootBrownoutStreak = 0;
String lastRunResetInfo = "";
unsigned long wifiActivityUntil = 0;

void setActivity(uint8_t a) {
  rtcActivity = a;
  rtcDiagMagic = RTC_DIAG_MAGIC;
}

String activityName(uint8_t a) {
  switch (a) {
    case ACT_IDLE:         return "zwykła praca";
    case ACT_BOOT:         return "start urządzenia";
    case ACT_DISPLAY:      return "częściowe odświeżanie ekranu";
    case ACT_DISPLAY_FULL: return "pełne odświeżanie ekranu";
    case ACT_WIFI:         return "start radia / łączenie z WiFi";
    case ACT_TCP:          return "łączenie z serwerem";
    case ACT_HTTP:         return "obsługa panelu WWW";
    default:               return "nieznana";
  }
}

String formatMinutes(uint32_t min) {
  if (min < 60) return String(min) + " min";
  return String(min / 60) + " h " + String(min % 60) + " min";
}

// Na samym początku setup(), przed pierwszym odświeżeniem ekranu
void diagOnBoot() {
  uint8_t act = (rtcDiagMagic == RTC_DIAG_MAGIC) ? rtcActivity : ACT_NONE;

  prefs.begin("diag", false);
  char phase = (char)prefs.getUChar("phase", 'R');
  uint32_t upmin = prefs.getUInt("upmin", 0);
  brownoutCount = prefs.getUInt("bocnt", 0);

  // Ile razy z rzędu napięcie siadło jeszcze podczas startu (zwykle przy starcie WiFi).
  // Każda kolejna próba startuje radio ostrożniej - patrz setup().
  bool bootBrownout = (esp_reset_reason() == ESP_RST_BROWNOUT && phase == 'B');
  bootBrownoutStreak = bootBrownout ? prefs.getUInt("bootbo", 0) + 1 : 0;
  prefs.putUInt("bootbo", bootBrownoutStreak);

  if (resetWasError()) {
    if (esp_reset_reason() == ESP_RST_BROWNOUT) prefs.putUInt("bocnt", ++brownoutCount);
    String info = resetReasonText();
    info += (phase == 'B') ? " podczas startu" : " po ok. " + formatMinutes(upmin) + " pracy";
    if (act != ACT_NONE) info += ", w trakcie: " + activityName(act);
    prefs.putString("last", info);
    // Restart w trakcie pracy zapisujemy osobno - to on zaczyna ewentualną pętlę
    // restartów przy starcie, a kolejne próby startu nie mogą go nadpisać
    if (phase != 'B') prefs.putString("lastrun", info);
    lastResetInfo = info;
  } else {
    lastResetInfo = prefs.getString("last", "");
  }
  lastRunResetInfo = prefs.getString("lastrun", "");

  prefs.putUChar("phase", 'B');
  prefs.putUInt("upmin", 0);
  prefs.end();
  setActivity(ACT_BOOT);
}

// Koniec setup() - od teraz restart liczy się jako "w trakcie pracy"
void diagBootDone() {
  prefs.begin("diag", false);
  prefs.putUChar("phase", 'R');
  prefs.putUInt("bootbo", 0);   // start się udał - pętla przerwana
  prefs.end();
  setActivity(ACT_IDLE);
}

void diagLoop() {
  unsigned long now = millis();
  if (rtcActivity == ACT_WIFI && (WiFi.status() == WL_CONNECTED || now > wifiActivityUntil)) setActivity(ACT_IDLE);

  // Czas pracy co 10 minut (144 zapisy na dobę - bez znaczenia dla żywotności flasha)
  static unsigned long lastSave = 0;
  if (now - lastSave >= 600000UL) {
    lastSave = now;
    prefs.begin("diag", false);
    prefs.putUInt("upmin", now / 60000UL);
    prefs.end();
  }
}

void markWifiConnecting() {
  setActivity(ACT_WIFI);
  wifiActivityUntil = millis() + 15000UL;
}

void diagClear() {
  prefs.begin("diag", false);
  prefs.putUInt("bocnt", 0);
  prefs.putString("last", "");
  prefs.putString("lastrun", "");
  prefs.end();
  brownoutCount = 0;
  lastResetInfo = "";
  lastRunResetInfo = "";
}

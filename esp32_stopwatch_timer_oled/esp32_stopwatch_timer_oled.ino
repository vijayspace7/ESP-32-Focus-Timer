
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ---------------- BITMAP ----------------
const unsigned char epd_bitmap_hanuman [] PROGMEM = {
  // enter your dislay image bitmap, create bitmap using https://javl.github.io/image2cpp/

};

// ---------------- PINS ----------------
const int SDA_PIN = 8;
const int SCL_PIN = 9;

const int BTN_MODE  = 2;
const int BTN_START = 3;
const int BTN_RESET = 4;

const int BUZZER_PIN = 5;
const int BUZZER_FREQ = 2000;

// ---------------- TIMING ----------------
const unsigned long DEBOUNCE_MS = 50;
const unsigned long LONG_PRESS_MS = 800;
const unsigned long SPLASH_MS = 2500;

// ---------------- MODES ----------------
enum MainMode {
  MODE_PICTURE,
  MODE_STOPWATCH,
  MODE_TIMER
};

enum RunState {
  STATE_IDLE,
  STATE_RUNNING,
  STATE_PAUSED,
  STATE_SETTING,
  STATE_FINISHED
};

MainMode currentMode = MODE_PICTURE;
RunState stopwatchState = STATE_IDLE;
RunState timerState = STATE_IDLE;

// ---------------- STOPWATCH ----------------
unsigned long swStartMillis = 0;
unsigned long swElapsedBeforePause = 0;

// ---------------- TIMER ----------------
int setHours = 0;
int setMinutes = 1;
int setSeconds = 0;

unsigned long timerDurationMs = 0;
unsigned long timerStartMillis = 0;
unsigned long timerRemainingBeforePause = 0;
int timerSetField = 0; // 0 HH, 1 MM, 2 SS

// ---------------- BUZZER ----------------
unsigned long lastBeepToggle = 0;
bool buzzerOn = false;

// ---------------- BUTTON STRUCT ----------------
struct Button {
  int pin;
  bool stableState;
  bool lastReading;
  unsigned long lastDebounceTime;
  unsigned long pressStartTime;
  bool longPressHandled;
};

Button btnMode  = {BTN_MODE, HIGH, HIGH, 0, 0, false};
Button btnStart = {BTN_START, HIGH, HIGH, 0, 0, false};
Button btnReset = {BTN_RESET, HIGH, HIGH, 0, 0, false};

// ---------------- FUNCTION DECLARATIONS ----------------
void updateButton(Button &btn);
bool isShortPress(Button &btn);
bool isLongPress(Button &btn);

void handleInputs();
void handleModeButtonShort();
void handleStartButtonShort();
void handleResetButtonShort();
void handleResetButtonLong();
void handleStartButtonLong();

void updateStopwatch();
void updateTimer();
void updateBuzzer();

void drawUI();
void drawPictureScreen();
void drawStopwatchScreen();
void drawTimerScreen();

unsigned long getCurrentStopwatchElapsed();
unsigned long getCurrentTimerRemaining();

void formatTimeHMS(unsigned long totalMs, char *buffer);
void formatStopwatch(unsigned long totalMs, char *buffer);

void startBeepPattern();
void stopBeepPattern();
void beepShort();

void recalculateTimerDuration();

// ---------------- SETUP ----------------
void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(BTN_MODE, INPUT_PULLUP);
  pinMode(BTN_START, INPUT_PULLUP);
  pinMode(BTN_RESET, INPUT_PULLUP);

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  ledcAttach(BUZZER_PIN, BUZZER_FREQ, 8);
  ledcWriteTone(BUZZER_PIN, 0);

  Wire.begin(SDA_PIN, SCL_PIN);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("SSD1306 allocation failed");
    while (true) {}
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  recalculateTimerDuration();

  // Startup splash image
  display.clearDisplay();
  display.drawBitmap(1, 0, epd_bitmap_hanuman, 126, 64, SSD1306_WHITE);
  display.display();
  delay(SPLASH_MS);

  currentMode = MODE_PICTURE;
}

// ---------------- LOOP ----------------
void loop() {
  updateButton(btnMode);
  updateButton(btnStart);
  updateButton(btnReset);

  handleInputs();
  updateStopwatch();
  updateTimer();
  updateBuzzer();
  drawUI();
}

// ---------------- BUTTON HANDLING ----------------
void updateButton(Button &btn) {
  bool reading = digitalRead(btn.pin);

  if (reading != btn.lastReading) {
    btn.lastDebounceTime = millis();
  }

  if ((millis() - btn.lastDebounceTime) > DEBOUNCE_MS) {
    if (reading != btn.stableState) {
      btn.stableState = reading;

      if (btn.stableState == LOW) {
        btn.pressStartTime = millis();
        btn.longPressHandled = false;
      }
    }
  }

  btn.lastReading = reading;
}

bool isShortPress(Button &btn) {
  static bool handledMode = false;
  static bool handledStart = false;
  static bool handledReset = false;

  bool *handledFlag = nullptr;
  if (btn.pin == BTN_MODE) handledFlag = &handledMode;
  if (btn.pin == BTN_START) handledFlag = &handledStart;
  if (btn.pin == BTN_RESET) handledFlag = &handledReset;

  if (btn.stableState == LOW) {
    if (handledFlag) *handledFlag = false;
    return false;
  }

  if (btn.stableState == HIGH && !btn.longPressHandled && btn.pressStartTime != 0) {
    unsigned long held = millis() - btn.pressStartTime;
    if (held >= DEBOUNCE_MS && held < LONG_PRESS_MS) {
      if (handledFlag && !(*handledFlag)) {
        *handledFlag = true;
        btn.pressStartTime = 0;
        return true;
      }
    }
  }

  return false;
}

bool isLongPress(Button &btn) {
  if (btn.stableState == LOW && !btn.longPressHandled) {
    if ((millis() - btn.pressStartTime) >= LONG_PRESS_MS) {
      btn.longPressHandled = true;
      return true;
    }
  }
  return false;
}

// ---------------- INPUT LOGIC ----------------
void handleInputs() {
  if (isShortPress(btnMode)) {
    handleModeButtonShort();
  }

  if (isShortPress(btnStart)) {
    handleStartButtonShort();
  }

  if (isShortPress(btnReset)) {
    handleResetButtonShort();
  }

  if (isLongPress(btnReset)) {
    handleResetButtonLong();
  }
  if (isLongPress(btnStart)) {
  handleStartButtonLong();
  }
}

void handleModeButtonShort() {
  stopBeepPattern();

  if (currentMode == MODE_TIMER && timerState == STATE_SETTING) {
    if (timerSetField == 0) {
      setHours = (setHours - 1 + 100) % 100;
    } else if (timerSetField == 1) {
      setMinutes = (setMinutes - 1 + 60) % 60;
    } else if (timerSetField == 2) {
      setSeconds = (setSeconds - 1 + 60) % 60;
    }
    recalculateTimerDuration();
    beepShort();
    return;
  }

  if (currentMode == MODE_PICTURE) {
    currentMode = MODE_STOPWATCH;
  } else if (currentMode == MODE_STOPWATCH) {
    currentMode = MODE_TIMER;
  } else {
    currentMode = MODE_PICTURE;
  }

  beepShort();
}

void handleStartButtonShort() {
  stopBeepPattern();

  if (currentMode == MODE_PICTURE) {
    return;
  }

  if (currentMode == MODE_STOPWATCH) {
    if (stopwatchState == STATE_IDLE) {
      swStartMillis = millis();
      swElapsedBeforePause = 0;
      stopwatchState = STATE_RUNNING;
    } 
    else if (stopwatchState == STATE_RUNNING) {
      swElapsedBeforePause = getCurrentStopwatchElapsed();
      stopwatchState = STATE_PAUSED;
    } 
    else if (stopwatchState == STATE_PAUSED) {
      swStartMillis = millis();
      stopwatchState = STATE_RUNNING;
    }
    beepShort();
  }

  else if (currentMode == MODE_TIMER) {
    if (timerState == STATE_SETTING) {
      if (timerSetField == 0) {
        setHours = (setHours + 1) % 100;
      } else if (timerSetField == 1) {
        setMinutes = (setMinutes + 1) % 60;
      } else if (timerSetField == 2) {
        setSeconds = (setSeconds + 1) % 60;
      }
      recalculateTimerDuration();
      beepShort();
      return;
    }

    if (timerState == STATE_IDLE) {
      recalculateTimerDuration();
      if (timerDurationMs > 0) {
        timerStartMillis = millis();
        timerRemainingBeforePause = timerDurationMs;
        timerState = STATE_RUNNING;
        beepShort();
      }
    } 
    else if (timerState == STATE_RUNNING) {
      timerRemainingBeforePause = getCurrentTimerRemaining();
      timerState = STATE_PAUSED;
      beepShort();
    } 
    else if (timerState == STATE_PAUSED) {
      timerStartMillis = millis();
      timerState = STATE_RUNNING;
      beepShort();
    } 
    else if (timerState == STATE_FINISHED) {
      timerState = STATE_IDLE;
      timerRemainingBeforePause = timerDurationMs;
      stopBeepPattern();
      beepShort();
    }
  }
}
void handleStartButtonLong() {
  if (currentMode == MODE_TIMER && timerState == STATE_SETTING) {
    recalculateTimerDuration();
    timerRemainingBeforePause = timerDurationMs;
    timerState = STATE_IDLE;
    beepShort();
  }
}
void handleResetButtonShort() {
  stopBeepPattern();

  if (currentMode == MODE_PICTURE) {
    return;
  }

  if (currentMode == MODE_STOPWATCH) {
    if (stopwatchState == STATE_PAUSED || stopwatchState == STATE_IDLE) {
      swElapsedBeforePause = 0;
      stopwatchState = STATE_IDLE;
      beepShort();
    }
  }

  else if (currentMode == MODE_TIMER) {
    if (timerState == STATE_SETTING) {
      timerSetField = (timerSetField + 1) % 3;
      beepShort();
      return;
    }

    if (timerState == STATE_PAUSED || timerState == STATE_IDLE || timerState == STATE_FINISHED) {
      recalculateTimerDuration();
      timerRemainingBeforePause = timerDurationMs;
      timerState = STATE_IDLE;
      beepShort();
    }
  }
}

void handleResetButtonLong() {
  if (currentMode == MODE_TIMER) {
    stopBeepPattern();

    if (timerState == STATE_IDLE || timerState == STATE_PAUSED || timerState == STATE_SETTING) {
      timerState = STATE_SETTING;
      timerSetField = 0;
      beepShort();
    }
  }
}

// ---------------- STOPWATCH ----------------
void updateStopwatch() {
}

unsigned long getCurrentStopwatchElapsed() {
  if (stopwatchState == STATE_RUNNING) {
    return swElapsedBeforePause + (millis() - swStartMillis);
  }
  return swElapsedBeforePause;
}

// ---------------- TIMER ----------------
void updateTimer() {
  if (currentMode != MODE_TIMER) return;

  if (timerState == STATE_RUNNING) {
    unsigned long remaining = getCurrentTimerRemaining();
    if (remaining == 0) {
      timerRemainingBeforePause = 0;
      timerState = STATE_FINISHED;
      startBeepPattern();
    }
  }
}

unsigned long getCurrentTimerRemaining() {
  if (timerState == STATE_RUNNING) {
    unsigned long elapsed = millis() - timerStartMillis;
    if (elapsed >= timerRemainingBeforePause) {
      return 0;
    }
    return timerRemainingBeforePause - elapsed;
  }

  if (timerState == STATE_PAUSED || timerState == STATE_FINISHED) {
    return timerRemainingBeforePause;
  }

  return timerDurationMs;
}

void recalculateTimerDuration() {
  timerDurationMs =
      ((unsigned long)setHours * 3600000UL) +
      ((unsigned long)setMinutes * 60000UL) +
      ((unsigned long)setSeconds * 1000UL);

  timerRemainingBeforePause = timerDurationMs;
}

// ---------------- BUZZER ----------------
void beepShort() {
  ledcWriteTone(BUZZER_PIN, BUZZER_FREQ);
  delay(50);
  ledcWriteTone(BUZZER_PIN, 0);
}

void startBeepPattern() {
  lastBeepToggle = millis();
  buzzerOn = true;
  ledcWriteTone(BUZZER_PIN, BUZZER_FREQ);
}

void stopBeepPattern() {
  buzzerOn = false;
  ledcWriteTone(BUZZER_PIN, 0);
}

void updateBuzzer() {
  if (timerState == STATE_FINISHED) {
    if (millis() - lastBeepToggle >= 300) {
      lastBeepToggle = millis();
      buzzerOn = !buzzerOn;

      if (buzzerOn) {
        ledcWriteTone(BUZZER_PIN, BUZZER_FREQ);
      } else {
        ledcWriteTone(BUZZER_PIN, 0);
      }
    }
  } else {
    ledcWriteTone(BUZZER_PIN, 0);
  }
}

// ---------------- DISPLAY ----------------
void drawUI() {
  display.clearDisplay();

  if (currentMode == MODE_PICTURE) {
    drawPictureScreen();
  } else if (currentMode == MODE_STOPWATCH) {
    drawStopwatchScreen();
  } else {
    drawTimerScreen();
  }

  display.display();
}

void drawPictureScreen() {
  display.drawBitmap(1, 0, epd_bitmap_hanuman, 126, 64, SSD1306_WHITE);
}

void drawStopwatchScreen() {
  char timeBuffer[16];
  formatStopwatch(getCurrentStopwatchElapsed(), timeBuffer);

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("STOPWATCH");

  display.setTextSize(2);
  display.setCursor(0, 18);
  display.println(timeBuffer);

  display.setTextSize(1);
  display.setCursor(0, 52);

  if (stopwatchState == STATE_IDLE) {
    display.print("IDLE");
  } else if (stopwatchState == STATE_RUNNING) {
    display.print("RUNNING");
  } else if (stopwatchState == STATE_PAUSED) {
    display.print("PAUSED");
  }
}

void drawTimerScreen() {
  char timeBuffer[16];

  unsigned long displayMs;
  if (timerState == STATE_SETTING) {
    displayMs = ((unsigned long)setHours * 3600000UL) +
                ((unsigned long)setMinutes * 60000UL) +
                ((unsigned long)setSeconds * 1000UL);
  } else if (timerState == STATE_RUNNING) {
    displayMs = getCurrentTimerRemaining();
  } else if (timerState == STATE_PAUSED || timerState == STATE_FINISHED) {
    displayMs = timerRemainingBeforePause;
  } else {
    displayMs = timerDurationMs;
  }

  formatTimeHMS(displayMs, timeBuffer);

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("TIMER");

  display.setTextSize(2);
  display.setCursor(0, 18);
  display.println(timeBuffer);

  display.setTextSize(1);
  display.setCursor(0, 44);

  if (timerState == STATE_IDLE) {
    display.print("IDLE");
  } else if (timerState == STATE_RUNNING) {
    display.print("RUNNING");
  } else if (timerState == STATE_PAUSED) {
    display.print("PAUSED");
  } else if (timerState == STATE_SETTING) {
    display.print("SETTING ");
    if (timerSetField == 0) display.print("HH");
    if (timerSetField == 1) display.print("MM");
    if (timerSetField == 2) display.print("SS");
  } else if (timerState == STATE_FINISHED) {
    display.print("DONE");
  }

  display.setCursor(0, 54);
  display.print("Hold Reset: Set");
}

// ---------------- FORMAT ----------------
void formatTimeHMS(unsigned long totalMs, char *buffer) {
  unsigned long totalSeconds = totalMs / 1000UL;
  int hours = totalSeconds / 3600;
  int minutes = (totalSeconds % 3600) / 60;
  int seconds = totalSeconds % 60;

  sprintf(buffer, "%02d:%02d:%02d", hours, minutes, seconds);
}

void formatStopwatch(unsigned long totalMs, char *buffer) {
  unsigned long totalCentiseconds = totalMs / 10UL;
  int minutes = (totalCentiseconds / 6000) % 100;
  int seconds = (totalCentiseconds / 100) % 60;
  int centiseconds = totalCentiseconds % 100;

  sprintf(buffer, "%02d:%02d.%02d", minutes, seconds, centiseconds);
}

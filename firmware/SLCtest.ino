// RP2040 Serial Lab — uses only built-in board hardware
// Board: Generic RP2040 (Arduino-Pico core by Earle F. Philhower, III)

// Shared state between Core 0 and Core 1
volatile bool core1Start = false;
volatile bool core1Done  = false;
volatile uint32_t core1Limit  = 0;
volatile uint32_t core1Primes = 0;

uint32_t bestReactionMs = 0; // 0 = no score recorded yet

// Pure helper safe to call from both CPU cores at the same time
bool isPrime(uint32_t n) {
  if (n < 2) return false;
  if (n == 2 || n == 3) return true;
  if (n % 2 == 0 || n % 3 == 0) return false;
  for (uint32_t i = 5; i * i <= n; i += 6) {
    if (n % i == 0 || n % (i + 2) == 0) return false;
  }
  return true;
}

float readSmoothTemp() {
  const int SAMPLES = 8;
  float sum = 0.0f;
  for (int i = 0; i < SAMPLES; i++) {
    sum += analogReadTemp();
  }
  return sum / SAMPLES;
}

void printMenu() {
  Serial.println();
  Serial.println("+----------------------------------------+");
  Serial.println("|    RP2040 Serial Lab (Board Only!)     |");
  Serial.println("+----------------------------------------+");
  Serial.println("  i  - Board info, chip ID & memory stats");
  Serial.println("  t  - Live die temperature bar graph");
  Serial.println("  b  - Dual-core vs 1-core prime race");
  Serial.println("  r  - BOOTSEL button reaction-time game");
  Serial.println("  m  - ASCII Mandelbrot fractal renderer");
  Serial.println("  h  - Show this menu again");
  Serial.println();
  Serial.println("Type a letter above and press Enter.");
}

void showBoardInfo() {
  Serial.println();
  Serial.println("--- RP2040 Board Info ---");
  Serial.print("Chip Unique ID : ");
  Serial.println(rp2040.getChipID());
  Serial.print("CPU Speed      : ");
  Serial.print(F_CPU / 1000000);
  Serial.println(" MHz (dual-core ARM Cortex-M0+)");
  Serial.print("Total Heap     : ");
  Serial.print(rp2040.getTotalHeap() / 1024);
  Serial.println(" KB");
  Serial.print("Free Heap      : ");
  Serial.print(rp2040.getFreeHeap() / 1024);
  Serial.println(" KB");
  Serial.print("Die Temp       : ");
  Serial.print(readSmoothTemp(), 1);
  Serial.println(" C");
  Serial.print("Uptime         : ");
  Serial.print(millis() / 1000.0f, 1);
  Serial.println(" s");
  if (bestReactionMs > 0) {
    Serial.print("Best Reflex    : ");
    Serial.print(bestReactionMs);
    Serial.println(" ms");
  }
  Serial.println();
}

void runTempMonitor() {
  Serial.println();
  Serial.println("--- Live RP2040 Die Temperature ---");
  Serial.println("Try gently warming the RP2040 chip (finger or warm breath).");
  Serial.println("Press BOOTSEL (or send 'q' + Enter) to stop.");
  Serial.println();

  // Clear any trailing line ending from the menu command
  delay(50);
  while (Serial.available()) {
    Serial.read();
  }

  const float MIN_C = 15.0f;
  const float MAX_C = 50.0f;
  const int BAR_WIDTH = 34;

  while (true) {
    if (BOOTSEL) {
      while (BOOTSEL) {
        delay(10);
      }
      break;
    }
    if (Serial.available()) {
      char c = Serial.read();
      if (c != '\r' && c != '\n' && c != ' ') {
        while (Serial.available()) {
          Serial.read();
        }
        break;
      }
    }

    float tempC = readSmoothTemp();
    float tempF = tempC * 1.8f + 32.0f;
    int filled = (int)(((tempC - MIN_C) / (MAX_C - MIN_C)) * BAR_WIDTH);
    if (filled < 0) filled = 0;
    if (filled > BAR_WIDTH) filled = BAR_WIDTH;

    Serial.print(tempC, 1);
    Serial.print(" C (");
    Serial.print(tempF, 1);
    Serial.print(" F) |");
    for (int i = 0; i < BAR_WIDTH; i++) {
      Serial.print((i < filled) ? '#' : '.');
    }
    Serial.println("|");

    // Poll frequently during the 400 ms pause so exiting feels snappy
    for (int i = 0; i < 40; i++) {
      if (BOOTSEL || Serial.available()) {
        break;
      }
      delay(10);
    }
  }
  Serial.println("Stopped temperature monitor.");
  Serial.println();
}

void runDualCoreRace() {
  const uint32_t LIMIT = 150000;
  Serial.println();
  Serial.print("--- Dual-Core Prime Race (2 to ");
  Serial.print(LIMIT);
  Serial.println(") ---");

  // 1) Single-core test (Core 0 only)
  Serial.print("Running on 1 core (Core 0)... ");
  uint32_t t0 = micros();
  uint32_t singleCount = 1; // Count prime number 2
  for (uint32_t n = 3; n <= LIMIT; n += 2) {
    if (isPrime(n)) {
      singleCount++;
    }
  }
  uint32_t singleUs = micros() - t0;
  Serial.print(singleUs / 1000.0f, 1);
  Serial.println(" ms");

  // 2) Dual-core test (interleave odd numbers so both cores share load evenly)
  Serial.print("Running on 2 cores (Core 0 + Core 1)... ");
  core1Done = false;
  core1Limit = LIMIT;
  __asm volatile("dmb" ::: "memory");

  uint32_t t1 = micros();
  core1Start = true;

  // Core 0 checks 2, plus 3, 7, 11, 15, ...
  uint32_t dualCount0 = 1;
  for (uint32_t n = 3; n <= LIMIT; n += 4) {
    if (isPrime(n)) {
      dualCount0++;
    }
  }

  // Wait for Core 1 (which checks 5, 9, 13, 17, ...)
  while (!core1Done) {
    __asm volatile("dmb" ::: "memory");
  }
  uint32_t dualUs = micros() - t1;
  uint32_t dualTotal = dualCount0 + core1Primes;

  Serial.print(dualUs / 1000.0f, 1);
  Serial.println(" ms");

  float speedup = (dualUs > 0) ? ((float)singleUs / (float)dualUs) : 0.0f;
  Serial.print("Primes found -> 1 core: ");
  Serial.print(singleCount);
  Serial.print(" | 2 cores: ");
  Serial.print(dualTotal);
  Serial.println((singleCount == dualTotal) ? " (MATCH!)" : " (MISMATCH!)");
  Serial.print("Dual-core speedup: ");
  Serial.print(speedup, 2);
  Serial.println("x faster");
  Serial.println();
}

void runReactionGame() {
  Serial.println();
  Serial.println("--- BOOTSEL Reaction Timer ---");

  if (BOOTSEL) {
    Serial.println("Release BOOTSEL first...");
    while (BOOTSEL) {
      delay(10);
    }
    delay(100);
  }

  // Re-seed using live timing and chip temperature noise
  randomSeed(micros() ^ (uint32_t)(readSmoothTemp() * 10000.0f));

  Serial.println("Wait for GO, then press BOOTSEL!");
  uint32_t waitMs = random(1500, 4500);
  uint32_t startWait = millis();

  while (millis() - startWait < waitMs) {
    if (BOOTSEL) {
      Serial.println("Too early! False start—try again.");
      while (BOOTSEL) {
        delay(10);
      }
      Serial.println();
      return;
    }
    delay(10);
  }

  Serial.println();
  Serial.println(">>> PRESS BOOTSEL NOW! <<<");
  uint32_t goMs = millis();

  while (!BOOTSEL) {
    if (millis() - goMs > 5000) {
      Serial.println("Timed out (5 seconds). Try again!");
      Serial.println();
      return;
    }
    delay(1);
  }

  uint32_t reactionMs = millis() - goMs;
  Serial.print("Reaction time: ");
  Serial.print(reactionMs);
  Serial.println(" ms");

  if (reactionMs < 200) {
    Serial.println("Rating: Lightning fast!");
  } else if (reactionMs < 275) {
    Serial.println("Rating: Quick reflexes!");
  } else if (reactionMs < 350) {
    Serial.println("Rating: Solid!");
  } else {
    Serial.println("Rating: Warm up and try again!");
  }

  if (bestReactionMs == 0 || reactionMs < bestReactionMs) {
    bestReactionMs = reactionMs;
    Serial.println("*** New personal best! ***");
  } else {
    Serial.print("Best so far: ");
    Serial.print(bestReactionMs);
    Serial.println(" ms");
  }

  while (BOOTSEL) {
    delay(10);
  }
  Serial.println();
}

void drawMandelbrot() {
  Serial.println();
  Serial.println("--- ASCII Mandelbrot Fractal ---");
  uint32_t startMs = millis();

  const int WIDTH = 74;
  const int HEIGHT = 26;
  const int MAX_ITER = 40;
  const char palette[] = ".,:-=+*#%@";
  const int paletteLen = 10;

  for (int row = 0; row < HEIGHT; row++) {
    float cy = -1.15f + (2.30f * row) / (HEIGHT - 1);
    char line[WIDTH + 1];
    for (int col = 0; col < WIDTH; col++) {
      float cx = -2.10f + (2.80f * col) / (WIDTH - 1);
      float x = 0.0f, y = 0.0f;
      int iter = 0;
      while (x * x + y * y <= 4.0f && iter < MAX_ITER) {
        float xTemp = x * x - y * y + cx;
        y = 2.0f * x * y + cy;
        x = xTemp;
        iter++;
      }
      line[col] = (iter == MAX_ITER) ? ' ' : palette[iter % paletteLen];
    }
    line[WIDTH] = '\0';
    Serial.println(line);
  }

  uint32_t elapsedMs = millis() - startMs;
  Serial.print("Rendered ");
  Serial.print(WIDTH * HEIGHT);
  Serial.print(" pixels in ");
  Serial.print(elapsedMs);
  Serial.println(" ms.");
  Serial.println();
}

// --- Core 0 ---
void setup() {
  Serial.begin(115200);
  while (!Serial) {
    delay(10);
  }
  delay(250); // Let Serial Monitor finish attaching
  printMenu();
}

void loop() {
  if (!Serial.available()) {
    return;
  }

  char cmd = Serial.read();
  if (cmd >= 'A' && cmd <= 'Z') {
    cmd += ('a' - 'A');
  }

  // Ignore spaces and line endings (works with any Serial Monitor ending setting)
  if (cmd == '\r' || cmd == '\n' || cmd == ' ') {
    return;
  }

  while (Serial.available()) {
    Serial.read();
  }

  switch (cmd) {
    case 'i': showBoardInfo();   break;
    case 't': runTempMonitor();  break;
    case 'b': runDualCoreRace(); break;
    case 'r': runReactionGame(); break;
    case 'm': drawMandelbrot();  break;
    case 'h':
    case '?':
    default:  printMenu();       break;
  }
}

// --- Core 1 ---
void setup1() {
  // Core 1 idles until Core 0 assigns work
}

void loop1() {
  if (core1Start) {
    core1Start = false;
    uint32_t limit = core1Limit;
    uint32_t count = 0;
    for (uint32_t n = 5; n <= limit; n += 4) {
      if (isPrime(n)) {
        count++;
      }
    }
    core1Primes = count;
    __asm volatile("dmb" ::: "memory");
    core1Done = true;
  }
  delayMicroseconds(100);
}

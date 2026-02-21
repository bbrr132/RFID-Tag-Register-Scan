// CheckFirmware_Menu_Name2Blocks_WithCarLot.ino
// MFRC522v2-based menu: password (1 block), name (2 blocks = 32 chars), custom (2 blocks = 32 chars)
// Car Lot stored in block 8 (safe) — DO NOT write to block 7 (sector trailer).

#include <MFRC522v2.h>
#include <MFRC522DriverSPI.h>
#include <MFRC522DriverPinSimple.h>
#include <MFRC522Debug.h>

MFRC522DriverPinSimple ss_pin(5);
MFRC522DriverSPI driver{ss_pin};
MFRC522 mfrc522{driver};

const byte KEY_DEFAULT_VAL = 0xFF;

// === Block mapping (physical block addresses) ===
// Note: avoid block 0 (manufacturer) and sector trailer blocks (3,7,11,15,...)
// IMPORTANT: block 7 is a sector trailer — DO NOT WRITE to it.
const byte BLOCK_PASSWORD = 1;   // password (16 bytes)
const byte BLOCK_NAME_A   = 2;   // name part 1 (16 bytes)
const byte BLOCK_NAME_B   = 4;   // name part 2 (16 bytes) - we skip block 3 trailer
const byte BLOCK_CUSTOM1  = 5;   // custom message part 1 (16 bytes)
const byte BLOCK_CUSTOM2  = 6;   // custom message part 2 (16 bytes)
const byte BLOCK_CARLOT   = 8;   // car lot (16 bytes) — safe block (NOT 7)

const size_t MAX_NAME_LEN = 32;   // 2 blocks
const size_t MAX_MSG_LEN  = 32;   // 2 blocks
const size_t MAX_CARLOT_LEN = 16; // single block

// Forward declarations
void printMenu();
String readSerialLine();
bool userPressedCancel(const String &s);
bool authenticateBlock(byte blockAddr);
bool writeBlockBytes(byte blockAddr, const byte *data16);
bool readBlockBytes(byte blockAddr, byte *buffer16);
bool readBlockString(byte blockAddr, String &out); // auth + read + convert
void haltAndStop();

// Menu handlers
void scanCardsForGantry();
void registerUsersMenu();
void deregisterUsers();
void registerName();
void registerCustomMessage();
void registerCarLot(); // new

void setup() {
  Serial.begin(115200);
  while (!Serial) ;
  mfrc522.PCD_Init();
  printMenu();
}

void loop() {
  if (!Serial.available()) {
    delay(50);
    return;
  }

  String opt = readSerialLine();
  if (opt.length() == 0) return;

  char selection = opt.charAt(0);
  switch (selection) {
    case '1': scanCardsForGantry(); break;
    case '2': registerUsersMenu();   break;
    case '3': deregisterUsers();     break;
    default:
      Serial.println(F("Invalid selection, choose 1, 2, or 3"));
      printMenu();
      break;
  }
}

// ================= MENU FUNCTIONS ================= //

void scanCardsForGantry() {
  Serial.println(F("\n\n========================================"));
  Serial.println(F("=== SCAN MODE ==="));
  Serial.println(F("========================================"));
  Serial.println(F("Hold card near reader."));
  Serial.println(F("Type 'C' + ENTER on Serial to return to main menu."));

  while (true) {
    // Check for serial cancel
    if (Serial.available()) {
      String s = readSerialLine();
      if (s.equalsIgnoreCase("C")) {
        Serial.println(F("Returning to Main Menu..."));
        printMenu();
        return;
      }
    }

    if (!mfrc522.PICC_IsNewCardPresent()) {
      delay(120);
      continue;
    }
    if (!mfrc522.PICC_ReadCardSerial()) continue;

    // Authenticate and read the password block
    if (!authenticateBlock(BLOCK_PASSWORD)) {
      Serial.println(F("Auth failed for password block."));
      haltAndStop();
      delay(300);
      continue;
    }

    byte pwdBuf[16];
    if (!readBlockBytes(BLOCK_PASSWORD, pwdBuf)) {
      Serial.println(F("Read failed (password)."));
      haltAndStop();
      delay(300);
      continue;
    }

    // Convert password block to string (stop at first zero)
    String storedPassword = "";
    for (int i = 0; i < 16; ++i) {
      if (pwdBuf[i] == 0) break;
      storedPassword += (char)pwdBuf[i];
    }

    if (storedPassword == "Password") {
      // Print UID
      Serial.print(F("User Present, Authenticated — UID: "));
      for (byte i = 0; i < mfrc522.uid.size; i++) {
        if (mfrc522.uid.uidByte[i] < 0x10) Serial.print("0");
        Serial.print(mfrc522.uid.uidByte[i], HEX);
        if (i + 1 < mfrc522.uid.size) Serial.print(" ");
      }
      Serial.println();

      // Read full name (two blocks)
      String namePart = "";
      String nameA, nameB;
      if (readBlockString(BLOCK_NAME_A, nameA)) {
        namePart += nameA;
      }
      if (readBlockString(BLOCK_NAME_B, nameB)) {
        // append only non-empty tail
        if (nameB.length() > 0) {
          if (namePart.length() > 0) namePart += " ";
          namePart += nameB;
        }
      }
      if (namePart.length() > 0) {
        Serial.print(F("Name: "));
        Serial.println(namePart);
      } else {
        Serial.println(F("Name: (not set)"));
      }

      // Read custom message if present (two blocks)
      String msg = "";
      String msgA, msgB;
      if (readBlockString(BLOCK_CUSTOM1, msgA)) {
        msg += msgA;
      }
      if (readBlockString(BLOCK_CUSTOM2, msgB)) {
        if (msgB.length() > 0) {
          if (msg.length() > 0) msg += " ";
          msg += msgB;
        }
      }
      if (msg.length() > 0) {
        Serial.print(F("Custom message: "));
        Serial.println(msg);
      } else {
        Serial.println(F("Custom message: (not set)"));
      }

      // Read Car Lot (single block)
      String carLot;
      int servoNumber;
      if (readBlockString(BLOCK_CARLOT, carLot)) {
        if (carLot.length() > 0) {
          Serial.print(F("Car Lot: "));
          Serial.println(carLot);
          servoNumber = carLot.toInt();
          Serial.println("servoNumber");
          Serial.println(servoNumber);
        } else {
          Serial.println(F("Car Lot: (not set)"));
        }
      } else {
        Serial.println(F("Car Lot: (read failed or not set)"));
      }

    } else {
      Serial.println(F("User Not Registered"));
    }
    Serial.println(F("\n\n\n\n\n"));
    haltAndStop();
    delay(600); // debounce between reads
  }
}

void registerUsersMenu() {
  Serial.println(F("\n\n========================================"));
  Serial.println(F("=== REGISTER MENU ==="));
  Serial.println(F("========================================"));
  Serial.println(F("1. Register Name (up to 32 chars)"));
  Serial.println(F("2. Register Custom Message (up to 32 chars)"));
  Serial.println(F("3. Register Car Lot (numeric, stored as text, up to 16 chars)"));
  Serial.println(F("Press 'C' to Return to Main Menu"));
  Serial.print(F("Enter option: "));

  String s = readSerialLine();
  if (s.equalsIgnoreCase("C")) { printMenu(); return; }
  if (s.length() == 0) { printMenu(); return; }

  switch (s.charAt(0)) {
    case '1': registerName(); break;
    case '2': registerCustomMessage(); break;
    case '3': registerCarLot(); break;
    default:
      Serial.println(F("Unknown option. Returning to main menu."));
      printMenu();
      break;
  }
}

void deregisterUsers() {
  Serial.println(F("\nDeregister selected. Present card to clear ALL used blocks."));

  while (true) {
    if (!mfrc522.PICC_IsNewCardPresent()) { delay(100); continue; }
    if (!mfrc522.PICC_ReadCardSerial()) continue;

    byte empty[16] = {0};

    // Clear each used block (authenticate per block)
    if (authenticateBlock(BLOCK_PASSWORD)) {
      writeBlockBytes(BLOCK_PASSWORD, empty);
    } else Serial.println(F("Auth failed: password block"));
    haltAndStop(); delay(200);

    if (authenticateBlock(BLOCK_NAME_A)) {
      writeBlockBytes(BLOCK_NAME_A, empty);
    } else Serial.println(F("Auth failed: name block A"));
    haltAndStop(); delay(200);

    if (authenticateBlock(BLOCK_NAME_B)) {
      writeBlockBytes(BLOCK_NAME_B, empty);
    } else Serial.println(F("Auth failed: name block B"));
    haltAndStop(); delay(200);

    if (authenticateBlock(BLOCK_CUSTOM1)) {
      writeBlockBytes(BLOCK_CUSTOM1, empty);
    } else Serial.println(F("Auth failed: custom block 1"));
    haltAndStop(); delay(200);

    if (authenticateBlock(BLOCK_CUSTOM2)) {
      writeBlockBytes(BLOCK_CUSTOM2, empty);
    } else Serial.println(F("Auth failed: custom block 2"));
    haltAndStop(); delay(200);

    if (authenticateBlock(BLOCK_CARLOT)) {
      writeBlockBytes(BLOCK_CARLOT, empty);
    } else Serial.println(F("Auth failed: car lot block"));
    haltAndStop();

    Serial.println(F("Deregister complete."));
    printMenu();
    break;
  }
}

// ================= SUB-FUNCTIONS ================= //

void registerName() {
  while (true) {
    Serial.println(F("\nPress 'C' to Return to Main Menu"));
    Serial.print(F("Enter Name (max 32 chars): "));
    String name = readSerialLine();
    if (userPressedCancel(name)) { printMenu(); return; }

    if (name.length() == 0) {
      Serial.println(F("Name empty. Aborting."));
      printMenu();
      return;
    }
    if (name.length() > MAX_NAME_LEN) {
      Serial.println(F("Error: name longer than 32 characters. Please re-type."));
      continue; // re-prompt
    }

    Serial.println(F("\nPresent card to write name & password (hold card near reader).."));

    // Wait for a card
    while (true) {
      if (!mfrc522.PICC_IsNewCardPresent()) { delay(100); continue; }
      if (!mfrc522.PICC_ReadCardSerial()) continue;

      // Prepare password block
      byte pwBytes[16] = {0};
      const char *pw = "Password";
      for (int i = 0; i < 16 && pw[i]; ++i) pwBytes[i] = (byte)pw[i];

      // Prepare name split into two 16-byte blocks
      byte nameA[16] = {0};
      byte nameB[16] = {0};
      size_t lenA = min((size_t)16, name.length());
      for (size_t i = 0; i < lenA; ++i) nameA[i] = (byte)name[i];
      if (name.length() > 16) {
        size_t lenB = min((size_t)16, name.length() - 16);
        for (size_t i = 0; i < lenB; ++i) nameB[i] = (byte)name[16 + i];
      }

      // Write password
      if (!authenticateBlock(BLOCK_PASSWORD)) {
        Serial.println(F("Auth failed for password block. Can't register."));
        haltAndStop();
        break;
      }
      if (writeBlockBytes(BLOCK_PASSWORD, pwBytes)) Serial.println(F("Password written.")); else Serial.println(F("Password write failed."));

      // Write name part A
      if (!authenticateBlock(BLOCK_NAME_A)) {
        Serial.println(F("Auth failed for name block A."));
        haltAndStop();
        break;
      }
      if (writeBlockBytes(BLOCK_NAME_A, nameA)) Serial.println(F("Name part 1 written.")); else Serial.println(F("Name write failed part1."));

      // Write name part B
      if (!authenticateBlock(BLOCK_NAME_B)) {
        Serial.println(F("Auth failed for name block B."));
        haltAndStop();
        break;
      }
      if (writeBlockBytes(BLOCK_NAME_B, nameB)) Serial.println(F("Name part 2 written.")); else Serial.println(F("Name write failed part2."));

      haltAndStop();
      Serial.println(F("Registration (name) complete."));
      printMenu();
      break;
    }
    break;
  }
}

void registerCustomMessage() {
  while (true) {
    Serial.println(F("\nPress 'C' to Return to Main Menu"));
    Serial.print(F("Enter Custom Message (max 32 chars): "));
    String msg = readSerialLine();
    if (userPressedCancel(msg)) { printMenu(); return; }

    if (msg.length() == 0) {
      Serial.println(F("Message empty. Aborting."));
      printMenu();
      return;
    }
    if (msg.length() > MAX_MSG_LEN) {
      Serial.println(F("Error: custom message longer than 32 characters. Please re-type."));
      continue; // re-prompt
    }

    // Split into two blocks
    byte msgA[16] = {0};
    byte msgB[16] = {0};
    size_t lenA = min((size_t)16, msg.length());
    for (size_t i = 0; i < lenA; ++i) msgA[i] = (byte)msg[i];
    if (msg.length() > 16) {
      size_t lenB = min((size_t)16, msg.length() - 16);
      for (size_t i = 0; i < lenB; ++i) msgB[i] = (byte)msg[16 + i];
    }

    Serial.println(F("\nPresent card to write custom message.."));
    while (true) {
      if (!mfrc522.PICC_IsNewCardPresent()) { delay(100); continue; }
      if (!mfrc522.PICC_ReadCardSerial()) continue;

      if (!authenticateBlock(BLOCK_CUSTOM1)) {
        Serial.println(F("Auth failed for message block 1."));
        haltAndStop();
        break;
      }
      if (writeBlockBytes(BLOCK_CUSTOM1, msgA)) Serial.println(F("Message part 1 written.")); else Serial.println(F("Write failed part1"));

      if (!authenticateBlock(BLOCK_CUSTOM2)) {
        Serial.println(F("Auth failed for message block 2."));
        haltAndStop();
        break;
      }
      if (writeBlockBytes(BLOCK_CUSTOM2, msgB)) Serial.println(F("Message part 2 written.")); else Serial.println(F("Write failed part2"));

      haltAndStop();
      Serial.println(F("Custom message registration complete."));
      printMenu();
      break;
    }
    break;
  }
}

// New: register Car Lot (numeric, stored as text in a single block)
void registerCarLot() {
  while (true) {
    Serial.println(F("\nPress 'C' to Return to Main Menu"));
    Serial.print(F("Enter Car Lot number (digits only, max 16 chars): "));
    String lot = readSerialLine();
    if (userPressedCancel(lot)) { printMenu(); return; }

    if (lot.length() == 0) {
      Serial.println(F("Car Lot empty. Aborting."));
      printMenu();
      return;
    }
    if (lot.length() > MAX_CARLOT_LEN) {
      Serial.println(F("Error: Car Lot entry longer than 16 characters. Please re-type."));
      continue; // re-prompt
    }
    // Validate digits-only
    bool allDigits = true;
    for (size_t i = 0; i < lot.length(); ++i) {
      if (!isDigit(lot[i])) { allDigits = false; break; }
    }
    if (!allDigits) {
      Serial.println(F("Error: Car Lot must be digits only. Please re-type."));
      continue;
    }

    Serial.println(F("\nPresent card to write Car Lot.."));
    while (true) {
      if (!mfrc522.PICC_IsNewCardPresent()) { delay(100); continue; }
      if (!mfrc522.PICC_ReadCardSerial()) continue;

      byte lotBuf[16] = {0};
      for (size_t i = 0; i < lot.length(); ++i) lotBuf[i] = (byte)lot[i];

      if (!authenticateBlock(BLOCK_CARLOT)) {
        Serial.println(F("Auth failed for car lot block. Can't write."));
        haltAndStop();
        break;
      }
      if (writeBlockBytes(BLOCK_CARLOT, lotBuf)) Serial.println(F("Car Lot written.")); else Serial.println(F("Car Lot write failed."));

      haltAndStop();
      Serial.println(F("Registration (Car Lot) complete."));
      printMenu();
      break;
    }
    break;
  }
}

// ========== helper implementations ==========

void printMenu() {
  Serial.println(F("\n\n========================================"));
  Serial.println(F("=== MAIN MENU ==="));
  Serial.println(F("========================================"));
  Serial.println(F("1. Scan Cards for Gantry"));
  Serial.println(F("2. Register Users"));
  Serial.println(F("3. Deregister Users"));
  Serial.print(F("Enter option: "));
}

String readSerialLine() {
  // Wait for a line and return trimmed string
  while (!Serial.available()) { delay(10); }
  String s = Serial.readStringUntil('\n');
  s.trim();
  return s;
}

bool userPressedCancel(const String &s) {
  return s.equalsIgnoreCase("C");
}

bool authenticateBlock(byte blockAddr) {
  MFRC522::MIFARE_Key key;
  for (byte i = 0; i < 6; i++) key.keyByte[i] = KEY_DEFAULT_VAL;

  MFRC522Constants::StatusCode status = mfrc522.PCD_Authenticate(
    MFRC522Constants::PICC_CMD_MF_AUTH_KEY_A,
    blockAddr,
    &key,
    &(mfrc522.uid)
  );

  Serial.print(F("Auth status code: "));
  Serial.println((int)status);

  if (status != MFRC522Constants::STATUS_OK) {
    Serial.print(F("Authentication failed (block "));
    Serial.print(blockAddr);
    Serial.println(F(")"));
    return false;
  }
  return true;
}

bool writeBlockBytes(byte blockAddr, const byte *data16) {
  // Caller should authenticate first
  MFRC522Constants::StatusCode status = mfrc522.MIFARE_Write(blockAddr, (byte *)data16, 16);
  Serial.print(F("Write status (block "));
  Serial.print(blockAddr);
  Serial.print(F("): "));
  Serial.println((int)status);
  return (status == MFRC522Constants::STATUS_OK);
}

bool readBlockBytes(byte blockAddr, byte *buffer16) {
  // Caller should authenticate first
  byte readBuf[18];
  byte size = sizeof(readBuf);
  MFRC522Constants::StatusCode status = mfrc522.MIFARE_Read(blockAddr, readBuf, &size);

  Serial.print(F("Read status (block "));
  Serial.print(blockAddr);
  Serial.print(F("): "));
  Serial.println((int)status);

  if (status != MFRC522Constants::STATUS_OK) return false;
  for (int i = 0; i < 16; ++i) buffer16[i] = readBuf[i];
  return true;
}

// Helper: authenticate+read block, convert to trimmed String (stops at first 0)
bool readBlockString(byte blockAddr, String &out) {
  out = "";
  if (!authenticateBlock(blockAddr)) return false;
  byte buf[16];
  if (!readBlockBytes(blockAddr, buf)) return false;
  for (int i = 0; i < 16; ++i) {
    if (buf[i] == 0) break;
    out += (char)buf[i];
  }
  return true;
}

void haltAndStop() {
  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
}

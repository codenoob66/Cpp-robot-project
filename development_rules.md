# AI Development Rules for ESP32 Camera 4WD Robot Car

To ensure that AI assistants do not disrupt, break, or corrupt the core working components of this robot car (camera streaming, motor differential drive, and web controls), all future modifications must strictly adhere to the rules outlined in this document.

---

## 1. Hardware Pin & Peripheral Constraints (THE "NEVER" RULES)

The ESP32-CAM has extreme pin constraints. Breaking these rules will lead to immediate hardware boot loops, camera clock failure, or vehicle malfunction.

### A. Core Motor Pins
* **LEFT Motor IN1/IN2:** GPIO 13 (`LEFT_M0`) and GPIO 12 (`LEFT_M1`)
* **RIGHT Motor IN3/IN4:** GPIO 14 (`RIGHT_M0`) and GPIO 15 (`RIGHT_M1`)
* **RULE:** **NEVER** reassign these pins or connect other hardware to them. They must remain dedicated to H-Bridge driver communication.

### B. LEDC Timer & Channel Allocation (Camera Isolation)
* **XCLK (Camera Clock):** Uses `LEDC_TIMER_0` and `LEDC_CHANNEL_0` (running at $20\text{ MHz}$).
* **Motor Control PWM:** Uses `LEDC_TIMER_1` and `LEDC_CHANNEL_4` to `LEDC_CHANNEL_7` (running at $2\text{ kHz}$).
* **RULE 1:** **NEVER** re-allocate or reuse `LEDC_TIMER_0` or `LEDC_CHANNEL_0` through `LEDC_CHANNEL_3` for motor or auxiliary PWM (e.g. buzzer, servo). Doing so will corrupt the camera clock, causing screen tearing or initialization failures.
* **RULE 2:** Any new PWM hardware (e.g., servo motor) must be allocated to a completely separate timer (such as `LEDC_TIMER_2`) and a free channel (e.g., `LEDC_CHANNEL_8` or higher).

### C. Forbidden GPIO Zones
* **GPIO 16:** **STRICTLY FORBIDDEN.** This pin is physically connected to the $4\text{ MB}$ external PSRAM. Accessing or toggling GPIO 16 will crash the ESP32 instantly because the camera stream and buffers require the PSRAM to be active.
* **GPIO 0:** **STRICTLY FORBIDDEN.** This is the camera's high-frequency clock input pin (`XCLK`). Changing its state will kill the camera.
* **GPIO 4:** Connected to the ultra-bright white Flash LED. Can be repurposed *only* if the user accepts that the flash will toggle.
* **GPIO 2:** Connected to the SD Card reader (`HS2_DATA0`) and acts as a bootstrapping pin. Only use if SD Card functionality is completely disabled and the pin is kept low/floating during boot.

---

## 2. Core Movement & Web Protocol Preservation

### A. Endpoint Integrity
* The movement routes (`/go`, `/back`, `/left`, `/right`, `/stop`) and the camera stream endpoint (`/stream` on Port 81) must **never** be deleted, renamed, or modified in behavior.
* The web control panel relies on a dead-man's switch philosophy:
  - Button hold down (mouse down / touch start) $\rightarrow$ triggers movement `/go`, `/left`, etc.
  - Button release (mouse up / touch end) $\rightarrow$ triggers `/stop`.
* **RULE:** Any changes to the web client in `app_httpd.cpp` must maintain this touch/mouse interaction contract.

### B. Serial Debugging Outputs
* Keep the standard serial outputs inside motion command handlers:
  - `Serial.println("Go");`
  - `Serial.println("Back");`
  - `Serial.println("Left");`
  - `Serial.println("Right");`
  - `Serial.println("Stop");`
* These logs are critical for verifying whether the controller is receiving commands even when the motor driver is powered off.

---

## 3. Safe Development & Verification Workflow

### A. Safe Compilation & Backup
* Before uploading any freshly compiled firmware, ensure that the original working binaries in `build/` are preserved as a safe rollback point.
* Always do a trial compile (dry run) before flashing to verify that there are no library or linker conflicts.

### B. Post-Flash Verification Checklist
Immediately after flashing new code, open the Serial Monitor ($115200\text{ baud}$) and verify the following sequence:
1. **[ ] Serial Boot Log:** Check that the boot log printed `Camera Ready! Use 'http://192.168.4.1' to connect`.
2. **[ ] Network Beacon:** Check that the unencrypted access point `"ESP32-CAM Robot"` appears on your device.
3. **[ ] Camera Stream:** Connect to the AP, open the browser to `192.168.4.1`, and verify that the video stream on Port 81 runs smoothly and with proper orientation.
4. **[ ] Motor Directions:** Press and hold each motion button, verifying the physical movements match the controls:
   - **Forward:** Both Left and Right wheels spin forward.
   - **Left:** Left wheels spin backward, Right wheels spin forward.
   - **Right:** Left wheels spin forward, Right wheels spin backward.
   - **Backward:** Both Left and Right wheels spin backward.
   - **Stop:** Wheels halt immediately upon button release.
5. **[ ] Flash LED:** Verify that "Light ON" and "Light OFF" toggle the camera's front flash LED.

---

## 4. Coding Practices for AI Assistants

1. **Surgical Edits Only:** Do not rewrite whole functions or files when a precise, targeted substitution or localized parameter adjustment is sufficient.
2. **Keep Out-of-the-Box Setup:** Do not comment out the hardware setup code `robot_setup()` or camera initialization parameters.
3. **Maintain Code Structure:** The custom control page served by `index_handler` in `app_httpd.cpp` is served as an inline string. Do not switch it to use `camera_index.h` unless specifically directed.

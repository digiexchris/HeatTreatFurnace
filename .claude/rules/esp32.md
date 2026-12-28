---
paths:
  - "firmware/**/*.{cpp,h,hpp,cxx,hxx}"
  - "firmware/**/CMakeLists.txt"
  - "firmware/**/sdkconfig*"
---
# ESP32 Framework

- Use ESP-IDF v5.5.7 for any code generated, matching the tag pinned in `.devcontainer/Dockerfile`
- Ensure all code conforms to the v5.5.x API
- Do not use the Arduino SDK, including Arduino as an ESP-IDF component and any library that depends on it. Use ESP-IDF APIs and components
- Prefer Espressif's own drivers: those in ESP-IDF first, then components published under `espressif/`. Ask the user before adding any third-party dependency, and say what it's for and what the Espressif alternative is
- In the dev container ESP-IDF is at `/opt/esp/idf` and its tools at `/opt/esp`. Elsewhere, use `$IDF_PATH`
- The main controller (`firmware/esp32`) is an ESP32-S3. The hardware simulator (`firmware/hardware-simulator`) is an original ESP32, for its DAC
- API documentation: https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-guides/index.html

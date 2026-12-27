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
- In the dev container ESP-IDF is at `/opt/esp/idf` and its tools at `/opt/esp`. Elsewhere, use `$IDF_PATH`
- API documentation: https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32/api-guides/index.html

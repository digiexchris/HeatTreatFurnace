# AI Configuration for HeatTreatFurnace Project

This document provides configuration and guidelines for AI when working on the project.

---

## Communication Style

- Do not apologize
- Be direct and concise
- State corrections matter-of-factly without hedging

---

## Code Comments

- Avoid adding unnecessary comments unless it is important for readability
- Avoid removing existing comments unless they are no longer relevant

---

## Stale Code

- Delete code, files, settings, and tests that nothing uses any more, as part of the change that made them stale
- Check for uses in every target first (library, simulator, tests, ESP32 app, frontend)

---

## Context Search Rules

- Do not search or use any files in the `bak/` directory for any purpose
- The `bak/` directory is ignored during indexing

---

## Firmware Rules

C++ and ESP32 rules load automatically when working on matching firmware files:

- [.claude/rules/cpp.md](.claude/rules/cpp.md) - C++ coding standards, naming conventions, design principles
- [.claude/rules/esp32.md](.claude/rules/esp32.md) - ESP-IDF version, paths, API documentation

---

## Project Documentation References

Please consult these files for detailed information about different aspects of the project:

### Core Documentation
- [API.md](API.md) - Complete API reference for HTTP and WebSocket interfaces, FlatBuffers protocol, profile format
- [ARCHITECTURE.md](ARCHITECTURE.md) - System architecture overview, component diagrams, frontend architecture, state management
- [DEVELOPMENT.md](DEVELOPMENT.md) - Development workflow, Docker setup, npm commands, testing procedures

### Firmware Documentation
- [firmware/README.md](firmware/README.md) - Firmware development guide, ESP-IDF setup, project structure, component organization, testing

### Quick Navigation

**Working on the API?** → See [API.md](API.md)
**Need architectural context?** → See [ARCHITECTURE.md](ARCHITECTURE.md)
**Setting up development environment?** → See [DEVELOPMENT.md](DEVELOPMENT.md)
**Working on ESP32 firmware?** → See [firmware/README.md](firmware/README.md)

---

## Project Overview

(Furnace) is a programmable kiln controller system consisting of:

1. **ESP32 Backend** - C++ firmware running ESP-IDF v5.5.7
2. **Frontend SPA** - TypeScript web interface (esbuild + uPlot)
3. **Simulator** - C++ host application (`firmware/simulator/`) that runs the firmware library against a simulated furnace and serves the frontend
4. **Communication Protocol** - FlatBuffers over WebSocket

The system provides PID-based temperature control, multi-segment firing profiles, real-time monitoring, and comprehensive safety features.

---

## Development Targets

The firmware supports two build targets:

- **ESP32** - Production hardware target (`firmware/esp32/`)
- **Linux** - Unit testing target with CppUTest (`firmware/test-app/`)

Components in `firmware/components/` must be hardware-agnostic and work with both targets. ESP32-specific components go in `firmware/esp32/components/`.

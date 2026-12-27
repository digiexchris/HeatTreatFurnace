# Profile files for testing

The web page and the firmware each check a profile, and must always agree. Both sets of tests run through these files:

- `firmware/test-app/main/Storage/test_Profiles.cpp`
- `frontend/e2e/editor.spec.ts`

`expected.txt` has a line for each file: its name, a tab, and the exact message it should give. For a good file it's `ok`, the start temperature, `wait_within` (`-` if the profile doesn't set it), and each target, all in °C. The limits are 20 to 1200°C.

The format is described in [profile-format.md](../../docs/user/profile-format.md).

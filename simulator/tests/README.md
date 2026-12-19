# Simulator tests

Headless Chrome tests. They use the simulated board or the mock server, never the real GLYPH.

```
npm install puppeteer-core ws
node test3.js        # check-in, tag, sort, faults and slider (65 checks)
node test_twin.js    # mirror on and off (10 checks)
node test_mirror.js  # live link to mock_glyph_server.js (18 checks)
```

Set `CHROME` to your Chrome path if it is not in the default Windows folder.
Last run on 19 December 2026: 93 passed, 0 failed.

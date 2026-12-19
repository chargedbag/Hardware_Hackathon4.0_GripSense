# Pick regression tests

Not executed on hardware in this review. Only prior step 1 console testing is established. Follow README.md power-up/calibration first, then docs/DEMO_REVIEW.md tests 1–9 after separate flash approval.

Part A acceptance:
- STOP outside a pick emits STOPPED to the current client.
- STOP in each active state must revoke step activity and freeze servo before events/logs; both coils remain powered when hold is latched, including RELEASE faults.
- Reconnect during a pick: new client receives PLACED and done, stale ACKs do not migrate; reconnect between enqueue and transmit must not erase events.
- Carry heartbeat: false CHECK, true LIFT/TURN/LOWER_PLACE, false RELEASE; internal carry retained until RELEASE completes.
- Test with undrained USB, saturated incoming/outgoing queues and slow socket; scope stop <=50 ms and measure heartbeat/ACK latency. These deadlines are not established by a build.

# Run Log

| Profile | Delay (ms) | Miss Rate | Overhead | Notes |
|---------|------------|-----------|----------|-------|
| A_mild  | 100        | 0.13%     | 1.95x    | Initial test of XOR FEC logic (N-1 XOR N-3). Instant recovery of lost packets worked beautifully. |
| B_mod   | 80         | 11.80%    | 1.95x    | Delay too aggressive. Profile B jitter can hit 80ms alone, meaning recovered packets (delayed by an extra frame) miss the deadline. |
| B_mod   | 125        | 0.33%     | 1.95x    | Increased delay. The N-1 XOR N-3 recovery easily kept the miss rate well under the 1.00% cap. Locked in the lowest valid delay at 125ms. |
| B_mod   | 85         | 0.87%     | 1.95x    | Shifted strategy to N XOR N-1, sent simultaneously. Allowed us to instantly recover missing packets and drastically slash DELAY_MS to 85ms! |

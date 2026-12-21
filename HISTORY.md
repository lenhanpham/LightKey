# LightKey history log

Product decisions and history for LightKey (lenhanpham/LightKey, forked from ViKey by Tony Dinh), written as user stories.
Each entry records what was asked, what was decided, and its status. Newest first.

Status values: **Shipped**, **Agreed**, **Rejected**.

## 76. Reduce memory use on both Windows and Linux

**Status:** Memory use was significantly reudced from 20 MB to 1MB, and fully tested on Windows

**Question"** (2026-12-16): Why does ViKey use quite significantly high amount of RAM (~20 MB) when it is running on Windows? Does it occupy the same high amount of RAM on Linux? The emoji workflow seems to be useless when users want to type more than one emoji icon at the same time. How to improve it? What is the best way to improve memory use and enhance emoji feature?

**Solutions**
- The core structure of the program has been redesigned to split the main typing function and emoji feature into two different processes so that the long-time running core typing process will keep running in background without using significantly high amount of RAM. The less frequently used emoji function is designed to run in an independent process and only takes memory when it is activated and run.
- Lossless data compression (2.32 MB saved, -67.6% .rodata):
  - Engine/BigramData.h: repacked as grouped w1 -> (w2_id: u16, logCount: u8) with 16-entry front-coded vocabularies (2,547,765 B → 713,137 B).
  - Engine/AutoSwitchData.h & Engine/EnglishFormsData.h: repacked into 16-entry front-coded blocks (VN 87 KB → 37.9 KB, EN 541.9 KB → 244.0 KB, English forms 252.1 KB → 115.1 KB).
  - Engine/Engine.cpp: added prefix-tracking asFcFind (zero copies/allocations inside blocks) and grouped asBuiltInPair. Engine.cpp.o shrank from 3,505,721 B → 1,187,639 B (-66.1%).

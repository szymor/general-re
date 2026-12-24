# initial notes for AI

This file is to be modified, removed, or extended according to AI wish, however its efforts should comply to rules listed here, and suggestions should be taken into consideration.

# my requirements and suggestions

Tech stack: C++ + wxWidgets + CMake
Platforms: Windows, Linux, MacOS

UI to be designed in such a way to be consistent across all platforms.

Network play should be adjusted or even completely rewritten (if needed) to support a server-client architecture. The server is supposed to be hosted publicly (for example on a publicly available VPS), whereas clients may hide behind the NAT. The game should support both IPv4 and IPv6. Present me a plan of changes before implementing them.

Any in-game resources, including music, are not licensed, so we can re-use and put them directly in our repository. Hence, the port will be quite different than other ports made till now from that perspective.

We do not need to be faithful down to every bit. If you see any bug, inform me about it, so I can decide whether we should fix it. I do not need source code parity, just game logic parity. Be sure to analyse and describe the game mechanics in a great detail.

Computer AI logic should be rewritten to Lua. The API should allow for future definitions of our own AI for enemies.

CI (GitHub) should be implemented as one of the last stages of porting.

# end notes

Discuss all of the above before writing down a porting/remaking plan. Ask questions if you have any doubts.

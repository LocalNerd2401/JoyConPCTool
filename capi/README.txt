joycon - Switch and Switch 2 controllers from C
===============================================

Everything you can call is in joycon.h, and example.c shows how to use it.
The library itself is written in C++, but your program only needs a C compiler.

Windows:  link with joycon.lib and keep joycon.dll next to your program.
          cl example.c joycon.lib

Linux:    gcc example.c -L. -ljoycon -Wl,-rpath,. -o example
          For Joy-Con 1 and Pro Controller, copy 60-joyconhub.rules to /etc/udev/rules.d/ and
          reconnect the controller, otherwise Linux won't let programs open it.

Connecting:
  Joy-Con 1 / Pro Controller: pair it in the system's Bluetooth settings.
  Joy-Con 2 / Pro Controller 2: don't pair it. Hold SYNC while your program runs.

Close Steam and similar tools first, because they use the same controllers.

Not affiliated with or endorsed by Nintendo. Third-party licenses are in the licenses folder.

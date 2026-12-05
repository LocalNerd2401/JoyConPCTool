Joy Con HUB for Linux (Ubuntu 24.04 or anything newer)

Start the app:
     ./JoyConHub

Joy-Con 1 and Pro Controller
  1. Let the app open your controllers (once):
       sudo cp 60-joyconhub.rules /etc/udev/rules.d/
       sudo udevadm control --reload
  2. Pair the controller in your Bluetooth settings. If it was already paired, reconnect it.

Joy-Con 2 and Pro Controller 2
  Don't pair these. Switch Bluetooth on, start the app and hold SYNC until the lights run.
  Hold SYNC again each time.

  If motion is choppy, or the app shows only 20-30 Hz, Linux is using a slow Bluetooth connection.
  Open /etc/bluetooth/main.conf as root, and set these under [LE]:
       MinConnectionInterval=6
       MaxConnectionInterval=6
  Then run:  sudo systemctl restart bluetooth
  This can affect other Bluetooth devices too. To undo it, put a # in front of both lines and restart
  Bluetooth again.

  If it connects and then drops, close your Bluetooth settings window: it keeps searching, which can cut the
  controller off. If that doesn't help, add this line in the same place, and restart Bluetooth the same way:
       ConnectionSupervisionTimeout=200
  Still dropping? Click Settings in the app, and try it with "Look for more Joy-Con 2" off. Also switch on
  "Record reports", and send us the newest file from the reports folder.

Close Steam first, because it uses the same controllers.

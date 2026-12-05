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

  If they keep disconnecting, or motion is choppy: click Settings in the app, then "Fix Bluetooth settings".
  Linux normally uses a slow connection and gives up on a controller after less than half a second of
  silence. The button asks for your password, keeps a copy of the old settings (main.conf.joyconhub-backup)
  and restarts Bluetooth. To do the same by hand, open /etc/bluetooth/main.conf as root and put these
  under [LE]:
       MinConnectionInterval=6
       MaxConnectionInterval=6
       ConnectionLatency=0
       ConnectionSupervisionTimeout=300
  Then run:  sudo systemctl restart bluetooth

  Still dropping? Close your Bluetooth settings window, because it keeps searching. In the app's Settings,
  try "Look for more Joy-Con 2" off, switch on "Record reports", and send us the newest report.

Close Steam first, because it uses the same controllers.

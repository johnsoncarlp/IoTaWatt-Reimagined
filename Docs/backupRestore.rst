==================
Backup and restore
==================

IoTaWatt's whole configuration (device settings, inputs, outputs, integrators, uploaders) is one file,
``config.txt`` on the SD card. Tools → Backup and restore saves it to your computer and puts it back.

What it holds, and what it doesn't
----------------------------------

* **In the backup:** everything you set up under Setup, including the uploaders' API keys, tokens and
  passwords. Keep the file private.
* **Not in the backup:** the data logs (the measurements themselves) and the IoTaWatt's own login
  passwords. To keep the data too, copy the SD card's ``iotawatt/`` folder (with the IoTaWatt switched
  off).

Saving a backup
---------------

Click ``Download the configuration``. The file is saved by your browser as
``iotawatt-config-<device name>-<date>.json``. It is the same JSON as ``config.txt``.

Restoring
---------

1. Choose the backup file and click ``Restore``.
2. The page checks that it is an IoTaWatt configuration and says what it holds: the device name and the
   number of inputs, outputs and integrators, and which uploaders are set up. Confirm to go on.
3. The configuration is saved the same way as a change made under Setup: the IoTaWatt checks it, keeps
   the previous one, and applies it. The page reloads with the restored settings.

Use it to go back to an earlier setup, or to set up a replacement IoTaWatt the same way.

The device name comes with the backup. Without passwords, restoring another IoTaWatt's backup renames
this one, and you reach it at the new name afterwards (see `Device Configuration <devConfig.html>`_).
With passwords set the name is part of the login, so it can't change: a backup naming another device is
refused (409, "This configuration is for another device") and nothing is restored. To move a
configuration to a device with another name, remove its passwords first, restore, and set them again.

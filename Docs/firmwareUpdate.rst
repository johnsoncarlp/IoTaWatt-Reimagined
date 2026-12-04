===============
Firmware update
===============

Tools → Firmware update installs a new version of IoTaWatt Reimagined over the network, without a USB
cable. You upload a release file from your computer; the IoTaWatt checks it, installs the firmware and
its web pages, and restarts. Your configuration and data logs are kept.

The IoTaWatt never fetches anything from the internet for this, and never updates itself: a new version
is installed only when you upload it.

Before you start
----------------

* **An admin password must be set** (Setup → Passwords): without one, uploads are refused. You are
  asked for the admin login when you upload.
  "Unrestricted LAN access" doesn't count here.
* **Download the release file**: the ``-release.bin`` file of a release on
  `GitHub <https://github.com/johnsoncarlp/IoTaWatt-Reimagined/releases>`__, for example
  ``03_00_00-release.bin``. The other file there (``iotawatt-reimagined-….bin``) is the image for USB
  and is not accepted here.
* The SD card needs about 4 MB free; a release file is at most 2 MB.
* A backup of the configuration (Tools → Backup and restore) is a good idea before any update.

Installing a release
--------------------

1. Open Tools → Firmware update. The page shows the firmware installed now.
2. Choose the release file, then click ``Upload and install``.
3. Keep the page open until it says the update is done. It shows four steps:

   * ``1/4 Uploading``, with a progress bar;
   * ``2/4 Checking the release and installing it``, about a minute;
   * ``3/4 Restarting``;
   * ``4/4 Done: now running …``. Log in again if the browser asks (the restart ends the login).

4. Reload the page to use the new version's web pages.

If the version that comes back isn't the one you uploaded, step 4 says so ("Installed …, but the device
reports …"): check the `message log <messageLog.html>`_.

**Logging pauses during the update.** While the file is received and installed the IoTaWatt doesn't
measure or log, so the data has a gap for the transfer, the installation (about a minute) and the
restart: usually a minute or two, longer over a slow Wi-Fi link. The message log records when the upload
started and how long it took. See `Troubleshooting <troubleshooting.html>`_.

What is accepted
----------------

* **IoTaWatt Reimagined releases**, signed with the release key built into the firmware.
* **A fork's own releases**, if the firmware was built with that fork's release key.
* **Your own builds**, only when ``Allow updates not signed with the release key`` is on (see below).

Not accepted:

* **Official IoTaWatt releases**: they are signed with another key. Their versions (``02_…``) are older,
  so the page first says the release is older; ticking ``Allow an older version`` only gets you to
  "Release not accepted". To go back to the original firmware, write it over USB (see the README).
* **An older version than the one running**, unless ``Allow an older version`` is ticked. A release
  candidate counts as older than its release: ``03_00_r3`` is older than ``03_00_00``.

The uploaded file is stored on the SD card, then checked whole before anything is unpacked or
installed: its structure, the length and name of every file in it, and its signature. A file that fails
any check changes nothing ("Release not accepted (signature, update key, or format). See the message
log."). If the firmware can't be written completely (a restart or power cut in the middle), the IoTaWatt
keeps running the previous version and installs none of the release's web pages.

Your own builds
---------------

For firmware you build yourself (see Building in the README). Such a release isn't signed with the
release key but with this IoTaWatt's own **update key**:

1. Under ``Your own builds``, click ``Generate``. The key (64 hexadecimal digits) is shown once: save it
   in a file on your computer.
2. Click ``Set key``. ``Remove key`` removes it again.
3. Tick ``Allow updates not signed with the release key``.
4. Build the firmware with your version number (eight characters, newer than the one running), for
   example ``03_00_01``: add ``-D IOTAWATT_VERSION='"03_00_01"'`` to the build flags of the ``core3``
   environment, then ``pio run -e core3`` in ``Firmware``. ``make_release.py`` refuses firmware that
   doesn't contain the version it is given.
5. From the repository's top folder, build the release with the key file::

       python3 Firmware/scripts/make_release.py --version 03_00_01 \
           --firmware Firmware/.pio/build/core3/firmware.bin --sd SD \
           --out 03_00_01-release.bin --update-key-file ~/my-iotawatt-update-key

6. Upload it as above.

Anyone with the update key can install firmware on this IoTaWatt (with its admin login), so keep the key
file private, and turn the option off when you don't need it.

A fork that publishes releases makes its own release key instead (``make_release.py --gen-key FILE``
saves the private key in FILE and prints the build flag with its public half) and builds its firmware with
that flag (see ``Firmware/IotaWatt/releaseKey.h``).

Messages
--------

The page shows why an upload was refused; the message log has the details. The most common:

``This release is older than the installed firmware. Allow an older version to install it.``
    Tick ``Allow an older version`` if you mean to go back. An official IoTaWatt release also gets this
    message: it can't be installed here (see above).
``Not an IoTaWatt release file.``
    Probably the USB image, not the ``-release.bin`` file.
``Upload not stored: the SD card is too full (an update needs 4 MB free).``
    Free some room on the SD card (the data logs are on it: don't delete those).
``Release not accepted (signature, update key, or format). See the message log.``
    A damaged download, an official IoTaWatt release, or your own build without the update key allowed.
``Use the Firmware Update page.``
    The upload came from somewhere other than this page (a script); use the page.

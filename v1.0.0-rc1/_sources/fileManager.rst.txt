=======================
File Manager and Editor
=======================

IoTaWatt file systems
---------------------

IoTaWatt has two file systems.
The primary file system is on the SD card, formatted as FAT32. It holds the configuration, the data and
message logs, and any files you put there.

The ESP8266 also has a small onboard file system (SPIFFS), which IoTaWatt uses for a few device-specific
files. Its names are flat, but the file manager shows it as folders under ``/esp_spiffs``.

The web pages themselves are built into the firmware, so you don't need to keep them on the SD card
(see `Device Configuration <devConfig.html>`_ for serving them from the SD card instead).

File manager
------------

Open it from ``Tools → Files``. It needs the admin login.

The left side is the folder tree, with each file's size. Click a folder to open it; the folder you
opened last is the *current folder*, shown in bold and named in the toolbar. Click a text file to open
it in the editor, or an image to preview it. Right-click a file or folder for more:

* **Files:** ``Edit`` (or ``View the end`` for a large file), ``Preview`` (images), ``Download``,
  ``Delete``.
* **Folders:** ``Expand`` / ``Collapse``, ``Refresh``, ``Upload here``, ``Delete`` (with everything in
  it).

Every delete asks for confirmation first.

Uploading and creating files
----------------------------

``Upload`` puts a file from your computer into the current folder under its own name, which the path
box shows and lets you change. You can also drop a file on the toolbar or on a folder. An existing file
is replaced only after you confirm. ``New file`` and ``New folder`` create them in the current folder.

Protected files
---------------

Some files can't be changed from here, so a slip can't break the device:

* ``config.txt`` (the configuration) is changed under Setup, or restored with
  `Backup and restore <backupRestore.html>`_.
* The IoTaWatt's own files in ``/iotawatt/`` (the data logs, the message log, the passwords) can't be
  replaced, and the ``/iotawatt`` folder can't be deleted.

Editor
------

The editor is built in and works without an internet connection. It has line numbers and colours for
JSON, HTML, JavaScript and CSS. ``Save`` (or Ctrl+S) writes the file; ``Discard changes`` reloads it as
saved. Before a ``.json`` file or ``config.txt`` is saved, it is checked to be valid JSON, and the
problem is shown with its line number if not. Leaving the page with unsaved changes asks first.

Text files larger than 10 KB (the message log, for example) open read-only, showing their last 10 KB:
saving only that part would replace the whole file. Download them to see all of it.

For heavier editing, download the file, edit it in your own editor and upload it back.

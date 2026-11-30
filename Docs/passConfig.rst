Passwords Configuration
=======================
The initial configuration has no access restrictions for reading or modifying device data or configurations.
If the device is exposed to the internet, then it can be read and modified from the internet without additional protections.
If untrusted actors can join your local network (WiFi LAN) then they can read and modify without additional protections.

If your LAN isn't secure, or you intend to provide access from the internet via port-forwarding, you should 
require authorization.  IoTaWatt supports two levels of authorization using the relatively secure 
digest password authorization protocol. This isn't the most secure method of authorization, nor is it the least. 
Given the limitations of an IoT device, you may find it is a reasonable balance between exposure and data value.

Administrative Authorization
----------------------------
To enable authorization, specify an *admin* password. 
Once enabled, all configuration and access, except for User level access described below, will require the password. 
The username is **admin**
Be sure to carefully note the password that you set, as IoTaWatt does not store the actual value and it cannot be recovered. 
There is a procedure to remove the Admin password, but it involves physically removing the SDcard.

User Authorization
------------------
The optional *user* password is a read-only login for programs that read your data: Home Assistant,
Node-RED, Telegraf, scripts. The username is **user**. It reaches the device's *data plane* only:
measurements and status (``/status``, ``/query``, ``/feed/*``, the saved Graph+ graphs) and the files in
a special ``/user/`` directory. It never reaches the configuration, the passwords, the file manager or
commands: those are the *control plane*, for the **admin** login. The endpoints are listed in
`HTTP API for integrations <api.html>`_. Give integrations the user login and keep the admin password
out of them.

Unrestricted LAN access
-----------------------
Checking this option allows access without a password for requests from the IoTaWatt's own subnet
(the network part of the requesting address matches the IoTaWatt's, by its subnet mask). Requests
from anywhere else, including through port forwarding from the internet, still need the login.
Anyone who can join that network, or another device on the same subnet, then has full access, so
use it only on a network you trust.

Setting and changing passwords
------------------------------
Hover over |Setup| and select |Passwords|. Specify a new **admin** password and optionally a **user** password.
Check the "Unrestricted LAN access" if so desired. Click |save|. 
Your changes will be saved. 

Once an admin password is set, changing or removing the passwords asks for the current admin password
first. Leaving the new admin password empty removes the passwords. While passwords are set, the
device name can't be changed (it is part of the password hash): remove them, rename, and set them
again.

The new password specifications will take effect immediately.

.. image:: pics/passConfig/configPasswords.png
    :scale: 60 %
    :align: center
    :alt: Passwords setup display

.. |Setup| image:: pics/SetupButton.png
    :scale: 60 %
    :alt: **Setup button**

.. |Passwords| image:: pics/passConfig/PasswordsButton.png
    :scale: 60 %
    :alt: **Passwords button**

.. |save| image:: pics/SaveButton.png
    :scale: 50 %
    :alt: **Save**
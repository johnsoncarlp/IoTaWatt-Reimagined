==================
Connecting to WiFi
==================

Purpose
-------

When IoTaWatt powers up, it attempts to connect to the 
last WiFi network used.
A connection must be established to an internet connected network if the real
time clock is not set, or to run the configuration utility,
or if logging to an external server like Emoncms is desired.
*It is strongly recommended to connect the IoTaWatt to a WiFi network
with a reliable internet connection*.

If the power-up connection is successful, 
the LED will begin to glow dull green.
This indicates that the IoTaWatt has connected 
and is in normal operating mode.
At this point you can skip ahead to the next 
section `Device Configuration <devConfig.html>`__

New connection
--------------

If the IoTaWatt has never been connected to a WiFi network (new),
or the last used network is not available, the ESP8266 will enter
AP (Access Point) mode when powered-up (not on a software restart).
This state is indicated when the LED flashes the 
three color sequence RED-GREEN-GREEN.
It will broadcast an SSID recognizable by the 
prefix ``iota`` followed by a unique number.
Connect to it using a smartphone or tablet.  
Use the password ``IotaWatt`` (case sensitive).
If the device was previously configured and the 
device name was changed,
that new name will be the password required in this step.

After connecting, a page will be rendered with several choices.  Select ``Configure WiFi``.

.. image:: pics/connectWiFi/CaptivePortal.jpg
    :scale: 50 %
    :align: center
    :alt: captive portal image

A few seconds may elapse while the IoTaWatt scans for the local networks,
then another page will be rendered allowing you to select one of the listed
networks, or specify another network not listed.

Note that the IotaWatt only supports 2.4 GHz wireless networks. If you have a 5 GHz
only network you can either enable 2.4 GHz on it, or create a separate (optionally hidden)
network on 2.4 GHz for the IotaWatt to use.

.. image:: pics/connectWiFi/SSIDpwd.jpg
    :scale: 50 %
    :align: center
    :alt: Specify Network image

Select your network and enter the password, then save. Once connected,
the new WiFi network credentials will be saved and the device 
will continue it's
startup procedure.  If you see another LED sequence, refer to 
the `troubleshooting <troubleshooting.html>`__ section.

When the LED glows dull green, proceed to the next step
`Device Configuration  <devConfig.html>`__

Changing to another network
---------------------------

A working IoTaWatt can move to another network without going back to setup mode. Go to
``Tools → Wi-Fi`` and click ``Change network…``. ``Scan`` lists the networks in range (or type the
name), enter the password and click ``Connect``.

If the IoTaWatt can't connect to the new network within about a minute (a wrong password, out of
range), it goes back to the network it was on, so a mistake doesn't leave it unreachable. Once it
connects, find it on the new network by its name (``http://<device name>.local``) or the address your
router gives it.

Where one network has several access points, the IoTaWatt also moves by itself to one that is clearly
stronger; see the roaming setting in `Device Configuration <devConfig.html>`_.

Forgetting the network (setup mode)
-----------------------------------

To set the IoTaWatt up from scratch on a network you can't reach from here (for example before moving
it to another building), use ``Tools → Wi-Fi``, ``Forget Wi-Fi (setup mode)``, ``Disconnect``. The
IoTaWatt disconnects and keeps measuring. The next time it is powered up and can't connect, it offers
its setup hotspot (``iota`` and a number; the password is the device name), as described in
`New connection`_ above.

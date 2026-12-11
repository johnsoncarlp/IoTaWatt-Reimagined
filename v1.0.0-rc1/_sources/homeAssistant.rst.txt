==============
Home Assistant
==============

Home Assistant reads IoTaWatt with its built-in **IoTaWatt** integration (it uses the ``iotawattpy``
library). Nothing needs to be installed on the IoTaWatt: Home Assistant pulls the readings over the
local network through the device's HTTP API.

Setting it up
-------------

1. On the IoTaWatt, set an **admin** password and a **user** password (Setup → Passwords, see
   `Setting up Passwords <passConfig.html>`_).
2. In Home Assistant, add the IoTaWatt integration and give it the IoTaWatt's address
   (``iotawatt.local``, its name, or its IP address).
3. When it asks for a login, use the username ``user`` and the user password. The user login reads
   measurements and status only; it can't change the configuration, so the admin password stays out
   of Home Assistant.

The integration creates sensors for the inputs and outputs. Outputs you define on the IoTaWatt (see
`Outputs <outputs.html>`_) appear as sensors too, so a value you need in Home Assistant can be
computed on the device.

What it asks the IoTaWatt for
-----------------------------

Each poll is a handful of requests: ``/status?wifi`` (twice, as the library connects),
``/status?inputs&outputs`` and ``/query`` (``show=series`` and ``select=...``). They are part of the
data plane described in `HTTP API for integrations <api.html>`_, which this firmware keeps compatible.
The firmware's tests pin the requests Home Assistant makes, so an update can't silently break them.

If sensors become unavailable
-----------------------------

* **401 in the Home Assistant log:** the login is wrong, or the passwords were changed on the IoTaWatt.
  Reconfigure the integration with the user login.
* **503 "Busy, try again shortly":** the IoTaWatt protects itself when it is low on memory or a caller
  sends requests faster than it can serve them. Each caller may send 10 data requests back to back
  (one Home Assistant poll is about 7), then one more every 0.4 seconds; Home Assistant retries by
  itself. Several programs polling the same IoTaWatt each get their own allowance.
* **No answer at all:** check that the IoTaWatt is on the network (its Status page, or
  `Accessing iotawatt.local <dotlocal.html>`_) and look at its `message log <messageLog.html>`_.

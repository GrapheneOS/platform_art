# How libadbconnection works

libadbconnection is the glue between three components, Frameworks, adb, and debugger agent (if connected). It is complex because it needs to route DDM [Dalvik Debug Monitor](../../dalvik/docs/debugmon.html) packet depending
on whether there is a debugger attached or not.

```
┌──────────────────┐         ┌───────────────────────┐         ┌───────────────────┐
│    FRAMEWORKS    ├────────>│   LIBADBCONNECTION    │<───────>│    DEBUG AGENT    │
└──────────────────┘         └───────────┬───────────┘         └───────────────────┘
                                         ▼
                             ┌───────────────────────┐
                             │          ADBd         │
                             └───────────────────────┘
```
## AppInfo

The simplest aspect handled is appInfo, i.e. the ability for apps to register themselves with adbd. [ActivityThread](https://source.corp.google.com/h/googleplex-android/platform/superproject/main/+/main:frameworks/base/core/java/android/app/ActivityThread.java;l=324;drc=be65a4f3e266ebdf2a0b3bf3db2fb2a2688e531a) uses native methods ([android.ddm.DdmHandleAppName.setAppName](https://source.corp.google.com/h/googleplex-android/platform/superproject/main/+/main:frameworks/base/core/java/android/app/ActivityThread.java;l=8037;drc=be65a4f3e266ebdf2a0b3bf3db2fb2a2688e531a)) resulting in ART calling into libadbconnection.
ADBd's abstract socket is opened and info about the app (arch, process name, packages names) is sent to it. This is also how adbd learns that an app has died, since the
abstract socket is closed.

## DDM/JDWP packets Routing

A much more complicated topic is JDWP/DDM packet routing. There is a single socket where packets are read/written which can be used by either libadbconnection or a debug
agent if one is attached. To save memory, a debug agent is only loaded when libadbconnection sees a JDWP packet for the first time.

### Sending packets
To send data is straight forward. A simple lock is used to make sure that only one entity is writing a packet to the socket at a time.

### Receiving packets
To receive data is more complex. As long as libadbconnection only sees DDM packets, it will read DDM packets and dispatch them to the framework. It uses an eventfd in order to wake up
the framework when DDM packets arrive and then calls `art::Dbg::DdmHandleChunk` (which eventually leads to `DdmServer.dispatch`).

As soon as a JDWP packet is received, libadbconnection will load the debug agent and stop reading packets from the socket. The debug agent now owns reading from it. It will
read and respond to JDWP packet it sees. However if a DDM packet is encountered, since the agent cannot handle it, it has to be able to send it to framework. This case follows a rather
 deep rabbit hole. Even though it is likely to be obsolete, it is documented here because it takes forever to mentally reconstruct the model each time we have to understand this component.

1. [DDMImpl.c chunk](https://source.corp.google.com/h/googleplex-android/platform/superproject/main/+/main:external/oj-libjdwp/src/share/back/DDMImpl.c;l=83;drc=54bdba42bc5440d34aa98f6aec1022a3a27001e6)

1. ART Extension (registered [here](https://source.corp.google.com/h/googleplex-android/platform/superproject/main/+/main:art/openjdkjvmti/ti_extension.cc;l=221;drc=f174b906d316edb10d34ea50933c1a68cee3178) and called [here](https://source.corp.google.com/h/googleplex-android/platform/superproject/main/+/main:art/openjdkjvmti/ti_ddms.cc;l=46;drc=54bdba42bc5440d34aa98f6aec1022a3a27001e6)).

1. [Dbg::DdmHandleChunk](https://source.corp.google.com/h/googleplex-android/platform/superproject/main/+/main:art/runtime/debugger.cc;l=200;drc=54bdba42bc5440d34aa98f6aec1022a3a27001e6)

1. Finally hitting [DdmServer.dispatch](https://source.corp.google.com/h/googleplex-android/platform/superproject/main/+/main:libcore/dalvik/src/main/java/org/apache/harmony/dalvik/ddmc/DdmServer.java;l=160;drc=2013c73e0333760b94dc0c1dc4c6d7e42a3574ae)

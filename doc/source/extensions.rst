.. Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
..
.. SPDX-License-Identifier: GPL-2.0-only

.. highlight:: cpp

Extensions
**********
This chapter collects extensions of the 'NR' module to additional 3GPP work items. They are
documented here as they mature.

NR-U
====
NR-U extends the 'NR' module to operation in **unlicensed spectrum**: it adds energy detection,
multiple channel-access managers (including duty-cycling) and Listen-Before-Talk (LBT) based
procedures (ETSI-compliant Category 2/3/4 LBT), as well as experimental Wi-Fi coexistence and
directional-LBT support. It is distributed as a **separate module** at
https://gitlab.com/cttc-lena/nr-u, with documentation at https://cttc-lena.gitlab.io/nr-u/ and
installation instructions in its ``README``. The current NR-U code is compatible with 5G-LENA v1.2
and ns-3.35; it is not under active development, although it may still be updated.

Sidelink
========
The NR sidelink extension adds **direct device-to-device communication** over the PC5
interface, supporting V2X and public-safety use cases. It implements Mode 2 (UE-selected)
resource allocation with sensing-based and random selection, dynamic and semi-persistent
scheduling, sidelink HARQ with PSFCH feedback, sidelink error models and adaptive MCS
control. It supersedes the earlier NR-V2X extension that was developed in a separate branch.
The design, traces, examples and tests are described in :doc:`sidelink`.

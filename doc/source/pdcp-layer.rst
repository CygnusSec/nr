.. Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
..
.. SPDX-License-Identifier: GPL-2.0-only

.. highlight:: cpp

PDCP layer
**********
The Packet Data Convergence Protocol (PDCP) layer was ported from the |ns3| 'LTE' module
(``LtePdcp`` became ``NrPdcp``) and then given the data transfer of the NR PDCP ([TS38323]_): the
COUNT of each SDU, the SN of 12 or 18 bits, and the reception with reordering, duplicate discard and
t-Reordering, or with out-of-order delivery. This section describes the entity as it stands in the
'NR' module.

Modelled and non-modelled features
==================================
The PDCP entity (``NrPdcp``, one per radio bearer) supports these functions:

* transfer of data (user plane or control plane);
* maintenance of the PDCP SNs and of the COUNTs ([TS38323]_, clause 5.2.1);
* reordering and in-order delivery, or out-of-order delivery, and duplicate discarding ([TS38323]_,
  clauses 5.2.2.1 to 5.2.2.3);
* the re-establishment of the entity at a handover ([TS38323]_, clause 5.1.2);
* transfer of the COUNTs, for use upon handover.

The following PDCP functions are intentionally **not** modelled:

* header compression/decompression of IP flows using ROHC;
* ciphering and deciphering of user-plane and control-plane data;
* integrity protection and verification of control-plane data, so an SRB carries no MAC-I;
* the PDCP control PDUs (status reports and ROHC feedback);
* the retransmission of the SDUs whose delivery the lower layers did not confirm, at the
  re-establishment of an AM DRB and at a data recovery ([TS38323]_, clauses 5.1.2 and 5.5);
* the timer-based SDU discard of the entity itself (see PDCP discard below);
* PDCP duplication and split bearers.

On transmit, the entity stamps each SDU with a timestamp tag (for the per-PDU delay trace), gives it
the COUNT TX_NEXT, adds the header with the SN, the low bits of the COUNT, and hands the PDU down to
RLC. On receive, it removes the header, records the transfer delay, derives the COUNT of the PDU and
delivers the SDU upward as described below. Figure :ref:`fig-pdcpDataFlow` shows the data path and
the SAP boundaries above (RRC/EPC) and below (RLC).

.. _fig-pdcpDataFlow:

.. figure:: figures/pdcp/pdcp_data_flow.*
   :align: center

   PDCP transmit and receive data flow.

Header and sequence number
==========================
The PDCP header (``NrPdcpHeader``) of a data PDU carries a 1-bit Data/Control (D/C) flag, reserved
bits and the SN: 2 bytes with a SN of 12 bits, or 3 bytes with a SN of 18 bits ([TS38323]_, clauses
6.2.2.2 and 6.2.2.3). ``NrPdcpHeader::SetSnLength()`` selects the length, which the transmitter and
the receiver of a direction must share. The SN is the low bits of the COUNT, a 32-bit value whose
high bits are the hyperframe number (HFN), so the COUNT goes on when the SN wraps.

Reception
=========
The receiver keeps the COUNTs RX_NEXT, RX_DELIV and RX_REORD ([TS38323]_, clause 7.1). It derives
the HFN of a received PDU from RX_DELIV and a window of half the SN space ([TS38323]_, clause
5.2.2.1), and discards a PDU whose COUNT is below RX_DELIV or was received before. Otherwise it
stores the SDU and:

* with in-order delivery, the default, delivers the stored SDUs with consecutive COUNTs from
  RX_DELIV on. An SDU behind a missing COUNT waits until the missing PDU arrives or t-Reordering
  expires. At the expiry, the receiver delivers the SDUs below RX_REORD and the ones that follow
  them in sequence, and restarts t-Reordering for a hole that remains ([TS38323]_, clause 5.2.2.2);
* with out-of-order delivery (outOfOrderDelivery configured), delivers each SDU at once. RX_DELIV
  and t-Reordering still advance as above, and the receiver still discards duplicates and PDUs below
  RX_DELIV.

``NrPdcp::SetTReordering()`` sets t-Reordering, where ``Time::Max ()`` is the infinity that the UE
applies when the field is absent: an infinite t-Reordering never expires. A t-Reordering
reconfigured while it runs restarts ([TS38323]_, clause 5.2.2.3).

Configuration
=============
The gNB RRC configures the PDCP of each DRB when it sets the DRB up, on both sides: it applies the
values to its own entity and sends them to the UE in the ``PdcpConfig`` of the ``DrbToAddMod``, the
fields of the PDCP-Config of [TS38331]_ that the model uses, which the real RRC protocol serializes.
The values come from the attributes of ``NrGnbRrc``:

* ``PdcpSnLength``, the SN of both directions, 12 bits by default;
* ``PdcpTReorderingUm``, the t-Reordering of the DRBs on RLC UM, 100 ms by default;
* ``PdcpTReorderingAm``, the t-Reordering of the DRBs on RLC AM, 100 ms by default. An infinite
  value, as in the conformance tests, would wait for the retransmissions of the RLC AM however long
  they take, but at a re-establishment the model does not retransmit the SDUs whose delivery the
  RLC did not confirm ([TS38323]_, clause 5.1.2), so the RLC data in flight at a handover is lost
  and would then hold the DRB for good;
* ``PdcpOutOfOrderDelivery``, false by default.

A t-Reordering must be one of the values of [TS38331]_, from 0 to 3000 ms, or infinite. The SRBs
use the default configuration of [TS38331]_, clause 9.2.1, with an infinite t-Reordering. With the
defaults, the NR RLC delivers each SDU as it arrives (see the :doc:`RLC layer <rlc-layer>` section),
and the PDCP restores the order. A PDU lost on RLC UM holds the SDUs behind it for t-Reordering at
the PDCP, where the LTE model held them at the RLC.

Service interface
=================
``NrPdcp`` exposes the PDCP service interface to the upper layer (RRC), divided into two parts:

* the ``NrPdcpSapProvider`` part is provided by the PDCP layer and used by the upper RRC layer;
* the ``NrPdcpSapUser`` part is provided by the upper RRC layer and used by the PDCP layer.

There are two service primitives:

* ``NrPdcpSapProvider::TransmitPdcpSdu`` -- RRC uses it to send an RRC PDU down to the PDCP entity at
  the transmitting peer;
* ``NrPdcpSapUser::ReceivePdcpSdu`` -- the PDCP entity uses it to deliver an RRC PDU up to the RRC
  entity at the receiving peer.

Below, ``NrPdcp`` uses the RLC service interface (``NrRlcSapProvider`` / ``NrRlcSapUser``) described
in the :doc:`RLC layer <rlc-layer>` section. Transmit and receive PDUs are reported through the
``TxPDU`` (RNTI, LCID, size) and ``RxPDU`` (RNTI, LCID, size, delay) trace sources.

PDCP discard
============
Although the PDCP entity itself performs no timer-based discard, the model includes a PDCP-discard
mechanism (carried over from the LTE port, where it lives in the RLC code): the RLC entity discards
an SDU on arrival when it does not fit in ``MaxTxBufferSize`` or, in ``NrRlcUm`` with
``EnablePdcpDiscarding``, when the head-of-line delay exceeds the discard timer (``DiscardTimerMs``
or, if zero, the QoS flow's packet delay budget). The PDCP entity asks the RLC entity before it
takes an SDU (``NrRlcSapProvider::AdmitPdcpSdu()``), and an SDU that the RLC entity would discard is
dropped above the PDCP entity, without a COUNT, and accounted via the TX-drop trace of the RLC. The
PDCP entity thus associates a COUNT with every SDU that it takes ([TS38323]_, clause 5.2.1), and no
SDU with a COUNT is discarded below it. Such a discard would leave a SN gap, which holds the SDUs
behind it for t-Reordering with in-order delivery ([TS38323]_, clause 5.3, NOTE 2), and a run of
them longer than half of the SN space would desynchronize the HFN of the receiver ([TS38323]_,
clause 5.2.1, NOTE 1). [TS38322]_, clause 5.4, lets the RLC entity discard an SDU only when the PDCP
entity requests it, so this mechanism, which [TS38323]_ does not define either, decides before the
PDCP entity takes the SDU.

Handover: re-establishment and COUNT continuity
================================================
During handover, the COUNTs of the **AM data radio bearers** carry on: the source gNB reads each AM
bearer's PDCP status (``GetStatus()``, the COUNTs TX_NEXT and RX_DELIV) and sends it over X2 (SN
STATUS TRANSFER, as an HFN and a SN of 12 bits), and the target gNB restores it with
``SetStatus()``. In-flight downlink data is forwarded over X2-U while the source is in
``HANDOVER_LEAVING`` and buffered at the target while it is in ``HANDOVER_JOINING``; a forwarded
packet whose tunnel is gone is dropped and traced. The UE re-creates its PDCP entities, after the
re-establishment of [TS38323]_, clause 5.1.2: an entity of a UM bearer delivers its stored SDUs in
ascending order of COUNT and starts over (``NrPdcp::Reestablish()``), and the new entity of an AM
bearer takes over the COUNTs, the stored SDUs and the running t-Reordering of the old one
(``NrPdcp::TakeOverStateFrom()``). UM bearers receive no SN transfer, and their entities at the
target gNB start over too. Figure :ref:`fig-pdcpHandover` summarizes this.

.. _fig-pdcpHandover:

.. figure:: figures/pdcp/pdcp_handover.*
   :align: center

   PDCP re-establishment and X2-U data forwarding during handover.

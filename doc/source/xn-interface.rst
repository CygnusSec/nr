.. Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
..
.. SPDX-License-Identifier: GPL-2.0-only

.. highlight:: cpp

Xn interface
************
The Xn interface logically interconnects two gNBs and is used to run Xn-based handover. It follows
the LTE Xn general principles of [TS36420]_ and the Xn Application Protocol of [TS36423]_, and
implements the Mobility-Management elementary procedures of the Xn-based handover described in
[TS36300]_ (Handover Request, Handover Request Acknowledge, SN Status Transfer, UE Context Release).
Only **seamless** handover is supported; **lossless** handover is not. The interface is modelled as a
point-to-point link with a dedicated device in each gNB, implemented by the ``NrEpcXn`` object
installed inside every gNB.

Like S1, Xn has a control plane and a user plane, carried over two UDP sockets per peer cell:

* **Xn-C** carries the Xn-AP PDUs. A real stack runs Xn-AP over SCTP; since SCTP is not modelled,
  **UDP** (port 4444) is used instead.
* **Xn-U** carries forwarded bearer data during handover, encapsulated over GTP-U/UDP/IP
  ([TS29281]_, port 2152). EPS-bearer QoS is not enforced on it.

An Xn interface between two cells is created with
``NrEpcXn::AddXnInterface(cell1, addr1, cell2, addr2)``. Unlike the LTE model (which allowed several
remote cells per interface through cell-id vectors), the NR model uses scalar cell ids, so each Xn
interface connects exactly one remote cell.

Xn service interface
====================
The Xn entity provides services to the gNB RRC through the Xn SAP, split into
``NrEpcXnSapProvider`` (provided by the Xn entity, used by RRC) and ``NrEpcXnSapUser`` (provided by
RRC, used by the Xn entity). RRC messages are carried as a transparent container inside the Xn
messages. The provider primitives (each mirrored by a ``Recv*`` callback on the user side) are:

* handover execution -- ``SendHandoverRequest``, ``SendHandoverRequestAck``,
  ``SendHandoverPreparationFailure``, ``SendSnStatusTransfer``, ``SendUeContextRelease``,
  ``SendHandoverCancel``;
* user-data forwarding -- ``SendUeData`` (Xn-U);
* Self-Organizing Network (SON) support -- ``SendLoadInformation``, ``SendResourceStatusUpdate``.

The corresponding Xn-AP messages are encoded by the ``NrEpcXn*Header`` classes (e.g.
``NrEpcXnHandoverRequestHeader``, ``NrEpcXnSnStatusTransferHeader``,
``NrEpcXnUeContextReleaseHeader``, ``NrEpcXnHandoverCancelHeader``). The SON primitives
(``LoadInformation``, ``ResourceStatusUpdate``) are not used by the current RRC; they are provided so
that SON algorithms can be developed on top of them.

:numref:`fig-xnap` shows the Xn-AP message exchange between the source and target gNBs during an
Xn-based handover (the SON primitives are included for completeness). The end-to-end, EPC-level view
of the same handover -- including the S1 path switch -- is in the :doc:`EPC <epc>` section.

.. _fig-xnap:

.. figure:: figures/epc/xnap.*
   :align: center

   Xn-AP message exchange between two gNBs.

Handover and data forwarding
============================
During an Xn handover the source gNB transfers each AM bearer's PDCP sequence-number state to the
target with SN Status Transfer (see the :doc:`PDCP <pdcp-layer>` section) and forwards in-flight
downlink data to the target over Xn-U: ``NrEpcXn::DoSendUeData`` adds a ``NrGtpuHeader`` with the
per-bearer forwarding TEID and sends it on the Xn-U socket. The handover leaving/joining windows are
bounded by the ``HandoverLeavingTimeoutDuration`` and ``HandoverJoiningTimeoutDuration`` attributes
of ``NrGnbRrc``. A source gNB whose HANDOVER REQUEST is not answered within
``HandoverPreparationTimeoutDuration`` (TXnRELOCprep, 1 s by default) cancels the handover and keeps
serving the UE. The end-to-end handover procedure
(including inter-numerology handover and the BWP switch) is described in the
:doc:`RRC <rrc-layer>` section.

Preparation of conditional handover, DAPS handover and LTM
==========================================================
Besides the messages of the basic handover, ``NrEpcXn`` encodes the Xn-AP messages and information
elements that conditional handover (CHO), DAPS handover and LTM use: the Conditional Handover
Information, the DAPS Request and Response Information and the LTM information of ``HANDOVER
REQUEST`` and ``HANDOVER REQUEST ACKNOWLEDGE``, and the messages ``HANDOVER SUCCESS``,
``CONDITIONAL HANDOVER CANCEL``, ``EARLY STATUS TRANSFER`` and the LTM information and
configuration update. The interface also carries ``RETRIEVE UE CONTEXT`` and ``S-NODE ADDITION``.

The gNB RRC implements the preparation phase of the three procedures. It ends when the UE holds
the configuration: the UE does not execute a conditional handover or an LTM cell switch, and a
handover negotiated with DAPS is performed as one without it.

* Conditional handover (TS 38.300 clause 9.2.3.4.2, steps 2 to 6). ``NrConditionalHandoverAlgorithm``
  selects the candidate cells from the measurement reports and their execution condition, one or
  two conditional events (condEventA3, condEventA4 or condEventA5). For each candidate the source
  sends a ``HANDOVER REQUEST`` with the Conditional Handover Information Request, and once
  acknowledged it sends the UE an RRCReconfiguration with the conditional reconfiguration, which
  the UE stores in VarConditionalReconfig. The candidate gNB keeps the UE context without the
  handover joining timeout, for ``NrGnbRrc::ChoCandidateValidity`` if set, after which it releases
  it with a ``CONDITIONAL HANDOVER CANCEL``. The source cancels the candidates with a ``HANDOVER
  CANCEL`` when the UE is released or handed over, or when its bearers change. The trace sources
  ``ChoPreparation``, ``ChoConfigured`` and ``ChoCandidateCancel`` of ``NrGnbRrc`` follow the
  candidates.
* DAPS handover (TS 38.300 clause 9.2.3.2.1, steps 3 to 6). With ``NrGnbRrc::DapsHandover`` the
  source requests DAPS for the DRBs that have a PDCP entity, the target accepts the requests and
  signals ``daps-Config`` for the accepted DRBs in the handover command.
* LTM (TS 38.300 clause 9.2.3.5.2, steps 1 and 2). With ``NrGnbRrc::EnableLtm`` the serving gNB
  prepares the candidate cells added with ``NrGnbRrc::AddLtmCandidate()`` for each connected UE,
  with a ``HANDOVER REQUEST`` that carries the LTM information, and gives the UE the candidate
  configurations with one RRCReconfiguration (``ltm-Config``). The candidates are released when
  the UE is released or handed over; the handover command then releases ``ltm-Config`` in the UE.

The NR-specific change on Xn is, as elsewhere, the QoS vocabulary: the bearer-setup item carries an
``NrQosFlow`` (with its 5QI) instead of an ``EpsBearer`` (with its QCI); the on-wire layout is
unchanged.

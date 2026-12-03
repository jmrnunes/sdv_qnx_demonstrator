# Partition guardian

Status: **version 1 built on 2026-12-03** ([qnx/guardian](../../qnx/guardian/README.md)): the guest's frames and processor time, a restart, giving up after too
many, a message on the cluster and a line in the auditor's record. The rest of this note is the draft of 2026-11-21: it records the decision that the Pi gets a
**partition guardian**, a small program whose only job is to keep the non-safety partition (the Linux infotainment guest, so far) inside the limits it was given,
and to contain it when it goes beyond them. Where sections 4, 6 and 8 say that something is not built or open, version 1 changes that only for what is named
here.

## 1. Purpose

The guardian does not look after the safety core or the cluster. They do not depend on it. It looks
after the other side: the infotainment must not use up what the safety side needs (processor time,
memory, storage, bandwidth on the shared paths), must not send requests it has no right to send, and,
if it is tampered with, must stay inside its own isolation.

Two reasons:

- **Safety.** A fault in a non-safety partition must not reach the safety functions (freedom from
  interference, ISO 26262). The hypervisor separates the partitions, but it enforces only the limits
  that are configured. It does not notice a guest that hangs or floods a shared path, and it does not
  decide to stop one.
- **Security.** A compromised infotainment (a bad media file, a flaw in a library, a tampered image) is
  a source of faults, and a deliberate one. The guardian limits what such a guest can do to the rest
  of the system, whatever the cause.

## 2. Where it runs (the safety core: decided; the guardian: open)

**Decided on 2026-11-21: the safety core runs as a process on the QNX host.** The evidence is
[S14](../studies/S14_placement_of_the_safety_core_timing.md): on the Pi 4 the host placement had a
worst-case delay of about 150 to 175 µs from a frame sent to the state readable with the demonstration
running and with the Linux guest stopped (with CPU load on the host, 5 frames went over 1 ms in the first
minutes of a 30-minute run, the largest on the first frame, not explained), against 3 to 4 ms for the guest
placement in those two conditions, which also needs the host to bridge the gateway's USB device into the guest. The limits of that
evidence are in S14. The consequence for this note: the host already runs the safety core, so the
guardian's agent on the host must be small, must not be able to stop the core, and must act on a guest by
its process id, never by name (S14 measured the harm of acting by name: the Linux guest's restart killed
the core's guest too).

What is decided for the guardian is that it exists, and since 2026-12-02 that it is **a small process on the QNX host**, limited as the auditor is
([auditor.md](auditor.md) section 2: below the core's priority, locked to one processor, not root where its job allows it), unless a need for a guest is shown. Its
job is to stop a guest, which a guest cannot do by itself. Not built. Where the cluster runs is still open. The reasoning, from the discussion of
2026-11-21, written before the measurement:

Why a hypervisor and guests at all: a different operating system on one chip (Linux for the
infotainment), fault containment at kernel level, an independent update and restart cycle, and one
chip instead of several. A guest is justified for a component that needs at least one of these.
Inside one QNX system the microkernel already isolates processes from each other, so a QNX guest next
to a QNX host is largely redundant for the isolation between processes. What a separate guest kernel
adds is separation from a kernel fault and from the shared host, which carries non-safety programs
(sound, viewer, touch), and a lifecycle of its own.

| Option for the guardian | For | Against |
|---|---|---|
| A process on the QNX host | Only the host can stop and restart a guest (`qvm` is a host process). The host is already trusted. It uses almost no memory, which matters on the 2 GB board. It works wherever the safety functions end up. | It shares the host kernel with the safety core, so it must be small and the core must not depend on it. |
| A guest of its own | Kernel separation from the host. It could run a different operating system (for example Zephyr) so that a fault of the safety core's operating system does not also disable it. | It cannot act on other guests without a command path to a minimal agent on the host. It costs RAM and a virtual CPU. Zephyr as a guest of the QNX Hypervisor on the Pi 4 is not verified. |

For the cluster, a guest needs the display passed through, because only one operating system instance
can own the display and there is no virtual GPU; the alternative is rendering into shared memory and
showing it from the host. For the safety core, a guest needs the gateway's USB device passed through
or a thin host bridge. Neither is verified on the Pi 4.

The placement of the safety core was decided with measurements on the Pi in both placements (S14). For the guardian
and the cluster the same kind of measurement is still to be made: memory on the 2 GB board, restart time, and
the cluster's behaviour with the Linux guest hung. Whichever is chosen, the host agent that stops a guest stays
small.

How a host process is kept safe to run, if that option is chosen:

- A separate process, with its own priority, and the least privilege that works.
- The safety core and the cluster keep running if the guardian stops. Its own liveness is checked by
  the auditor or the core, and the cluster shows when it is missing.
- It is small: few checks, one family of actions. Every check is a requirement with a test.

## 3. Roles

| Part | Role | Acts? |
|---|---|---|
| Safety core | receives and checks vehicle messages, the only writer of the shared vehicle state | yes, on the vehicle path |
| Auditor | observes and records what the core and the guardian did, with the test tag ([auditor.md](auditor.md): a process on the host, built in version 1) | no |
| Partition guardian | enforces limits on the non-safety partition and contains it | yes, on the non-safety partition only |

The observer and the enforcer are separate on purpose: the part that records is never the part that
intervenes, so the record stays independent. The guardian's own actions go into the auditor's log.

## 4. What it would check and do (plan, nothing built, nothing verified)

The first step is a list of every resource or path the Linux guest could misuse, each marked as
*capped by configuration*, *checked by the guardian* or *not covered*. That list is the design input
and, later, the test catalogue.

| Resource or path | Possible check | Status |
|---|---|---|
| Memory the guest can map | the guest sees only its configured RAM; the vehicle-state region is mapped read-only for readers | read-only mapping not verified |
| Processor time | the guest's use of the processor stays below a budget; the cluster and the core keep their timing | per-guest accounting on this Pi build not verified |
| Storage | the guest runs from an image in memory, so what it can fill is capped by its RAM | to confirm in the configuration |
| Shared rings (sound, touch) | rate and size limits; a flood is cut | not designed |
| Frames to the viewer | frames keep arriving; a stalled guest is detected (the viewer already shows a red cross after 0.5 s) | partly present |
| Requests to the vehicle (hazard button, rear steering, braking, and drive commands if an autonomy stack is added) | rate and type limits, channel cut on a flood; the core's own validation is the one relied on ([qm_requests.md](qm_requests.md)) | not designed; the hazard button is undecided, see [infotainment_design.md](infotainment_design.md) section 3 |
| Interrupts and the shared hardware (cache, memory controller) | timing of the cluster and the core is measured under load in the guest | not started |

Actions: stop and restart the guest (`slay -f qvm`, then start it again), stop the audio programs, cut
the touch path. The details, and the limit on restarts, are open.

## 5. Security

What it gives: a guest that is tampered with is held to the same limits as one that has a fault, and
the host can stop it.

What it does not give, written down so that it is not assumed:

- A guest that stays inside its limits is not detected. The guardian checks behaviour against limits;
  it does not recognise an attack.
- The hypervisor is in the trusted base. A flaw in it defeats the guardian and everything else.
- Everything that comes from the guest is untrusted input for the guardian: the guardian reads little
  of it and keeps what it reads simple, because its reading of the shared paths is itself an attack
  surface.
- No secure boot, no signed images and no network security are part of this decision.

## 6. Testing it

The planned demonstration is a measured sequence: put a fault in the Linux guest (hang, flood of a
ring, an out-of-range request, a processor hog), and record when the guardian detected it, what it
did, and the timing of the cluster and the safety core during the run, from the auditor's log. The
claim made is only what the run shows. Shared hardware (cache, memory controller) is the part
that partition configuration cannot remove, so the load tests are run with it in mind.

## 7. Prior art

Supervising a non-critical partition from the host is an established idea. This project applies it
on open hardware and measures it; it does not claim the idea.

- Health monitors for a guest partition, with restart as a remedy, running in the host, the
  hypervisor or both: [US patent 9098609](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/9098609)
  and [US patent 8713378](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/8713378).
- Layers of detection and recovery for mixed-criticality systems (watchdogs, heartbeats, deadline
  monitors, partition supervisors): [CentOS Automotive SIG, mixed criticality](https://sigs.centos.org/automotive/features-and-concepts/con_mixed-criticality.html)
  and [Patsnap overview](https://eureka.patsnap.com/blog/research-report/mixed-criticality-software-vehicles-isolation-scheduling-certification/).
- AUTOSAR Adaptive health monitoring and its recovery actions: [AUTOSAR R24-11 Health Monitoring](https://www.autosar.org/fileadmin/standards/R24-11/FO/AUTOSAR_FO_ASWS_HealthMonitoring.pdf).
- Physical separation (a main SoC for QM and ASIL-B, a microcontroller for ASIL-D) against one SoC with
  a hypervisor: [Synopsys, zonal architectures](https://www.synopsys.com/content/dam/synopsys/designware-ip/documents/presentations/arc-summit/2022/arc22-auto-virtualized-ai-workloads-auto-zonal-architectures-fergus-casey.pdf).
- Partitioning alone does not remove interference through shared cache, memory controller and
  accelerators (a vendor article, not a standard): [Promwad, mixed-criticality scheduling](https://promwad.com/news/mixed-criticality-scheduling-asil-d-qos-multimedia-shared-cores)
  and [Promwad, secure partitioning](https://promwad.com/news/secure-partitioning-in-automotive-hypervisors-central-compute).
- Measuring interference between partitions of a static-partitioning hypervisor: [SP-IMPact, arXiv 2501.16245](https://arxiv.org/pdf/2501.16245).
- QNX Hypervisor protection and temporal isolation (vendor documentation): [QNX Hypervisor 8, protection strategies](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.hypervisor.user/topic/qhs/isolation.html).

The sources are from a first, short search (2026-11-21). Several are vendor material or patents, not
standards, and the search did not look for a published interference study on the Pi 4 or on QNX.

## 8. Open points

- The list of section 4 completed and every row classified.
- Whether per-guest processor use can be read from the host on this Pi build, and whether processor
  budgets (adaptive partitioning) can be set.
- Whether the read-only mapping of the vehicle-state region holds for the Linux guest.
- The response policy: which action for which check, how many restarts, what the cluster shows.
- How long the Linux guest takes to restart on the 2 GB and on the 8 GB board.
- Where the guardian and the cluster run (section 2); the safety core is decided.
- How the guardian is hazard-analysed: it is safety related by its effect on the safety side, even
  though it only touches the non-safety partition.

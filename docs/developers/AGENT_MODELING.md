# Agent modeling (DSM3)

The C++23 agent core runs inside the existing discrete-event simulation. `AgentNetwork`
extends `DirectedGraphNetwork`; an `Entity` arriving at `ModalModel` authorizes one
round. Agents are model data, not entities. No additional clock, event scheduler,
GUI, remote provider or language model is required.

## Components

| Type | Responsibility |
| --- | --- |
| `AgentNode` | Persistent agent key, behavior reference and world definition. |
| `AgentChannel` | Directed permission to send between two nodes. No message queue. |
| `AgentBehavior` | Abstract, immutable strategy: observation to decision or error. |
| `AgentWorldModel` | Typed schema and initial values, copied independently per agent. |
| `AgentEnvironment` | Shared property definitions, observation and conflict resolution. |
| `AgentNetwork` | Activation, topology validation, replication reset and modal completion. |

`agents::Runtime` prepares and publishes a round. `agents::MessageBroker` validates
sends and builds the next queue using a read-only route set. Behaviors receive
value observations, not graph, kernel or entity pointers. Extend `AgentBehavior`
for a different model; override environment observation/resolution for a different
environment. The initial implementation supports scalar properties, not spatial
movement or dynamic populations.

## Round contract

1. Observe the previous published private worlds and environment, plus messages
   available for this round.
2. Evaluate each agent once. A decision proposes own-world updates, environment
   mutations and explicit recipient/text pairs. A no-op is a successful decision.
3. Prepare the entire next state, validate schemas, bounds, routes and limits, then
   publish with a no-throw ownership swap. Environment reduction and message order
   follow logical agent keys, independently of evaluation order.
4. Call the optional `record` observer after publication. The observer receives a
   const state; copy it if a history is needed. Observer exceptions invalidate the
   run after publication and never trigger an automatic retry.

Sends in round k are available in k+1. Inboxes are consumed only on successful
publication; a policy must copy information into its private world to remember it.
Two arrivals at the same simulated time are two consecutive rounds, with the
second observing the first. The entry port is `tick` (presence authorizes even a
numeric zero). Successful activation presents exactly one `completed` output,
carrying the committed round, normally bound to the entity attribute `AgentRound`.

Environment properties declare `ReadOnly`, `SumInt64`, or `ReplaceExclusive`.
Two exclusive writers conflict even if their values agree. Integer sums use a
fixed order and checked arithmetic; mixed operations, unknown properties, wrong
types, nonfinite reals and bound violations fail the entire round. Private worlds
accept only their declared keys and types.

Default guards: 4,096 UTF-8 bytes per nonempty message, 1,024 sends per round,
4 MiB pending message payload per network and 16 KiB encoded private values per
agent. Set `network->limits` before execution. These are configurable guards, not
measured capacity claims. Channels must be directed and unweighted, without
self-loops or parallel links. Cycles are allowed.

## Configuration, persistence and failure

The model owns registered definitions; the network owns its transient state.
Definitions may be shared, but private worlds, queues and environment values are
independent copies. Each replication rebuilds initial values and increments an
epoch used in observations. Node/channel instances belong to one network. To edit
topology after execution, reload the model; paused execution is not editable.
Direct C++ schema changes are detected before the next activation and invalidate
the run. Compiled policies must honor the immutable behavior contract.

The `.gen` file stores configuration and references once, not live worlds or queues.
Cross-record resolution runs after all data has loaded. Agent plugins opt into
complete loading: skipped/invalid records or unresolved references reject the
load, preserving the already open model. Other plugins retain the existing partial
recovery policy. Checked serialization rejects a failed record before replacing
the existing destination file.
An agent network also rejects saving an unregistered referenced factory, so the
ordinary partial-save policy cannot silently omit a custom behavior.

Pre-publication failures preserve worlds, environment and queues, mark `FAILED`,
expose response `ABM.valid=0` and request simulation stop. The all-absent result
uses the existing modal path to remove the current entity. No error branch is
expected to execute after stop. The inherited activation statistic counts attempts;
it is not a committed-round counter. Normal replication end is `COMPLETE` and
user stop is `INTERRUPTED`. A failed run stays `FAILED` until replication reset.

## Build and demonstrate

On a POSIX host with a C++23 compiler, CMake >= 3.24, Ninja and Python:

```sh
cmake -S . -B build/dsm3 -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DGENESYS_BUILD_TESTS=ON -DGENESYS_BUILD_TERMINAL_APPLICATION=OFF \
  -DGENESYS_BUILD_GUI_APPLICATION=OFF -DGENESYS_ENABLE_PYTHON_INTEGRATION=OFF
cmake --build build/dsm3 --target genesys_test_agents genesys_public_consultation -j 4
ctest --test-dir build/dsm3 -L abm --output-on-failure
build/dsm3/source/tests/genesys_public_consultation \
  models/PublicConsultation.gen build/dsm3/consultation.jsonl
```

Python is still needed for test tooling. Disabling embedded Python does not remove
that requirement. For MSYS2 GCC, additionally configure `-DCMAKE_CXX_FLAGS=-D_GNU_SOURCE`,
`-DCMAKE_CXX_LINK_GROUP_USING_RESCAN_SUPPORTED=TRUE` and
`'-DCMAKE_CXX_LINK_GROUP_USING_RESCAN=LINKER:--start-group;LINKER:--end-group'`.
MSYS2 does not provide AddressSanitizer. CMake probes support before enabling the
existing lifetime test's sanitizer flags; the functional test still runs without
them. This is not an equivalent sanitizer validation host.

For Linux memory and undefined-behavior checks, configure a separate build. The
flags below instrument the core libraries as well as the test executables:

```sh
cmake -S . -B build/dsm3-sanitized -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DGENESYS_BUILD_TESTS=ON -DGENESYS_BUILD_TERMINAL_APPLICATION=OFF \
  -DGENESYS_BUILD_GUI_APPLICATION=OFF -DGENESYS_ENABLE_PYTHON_INTEGRATION=OFF \
  '-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all' \
  '-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address,undefined'
cmake --build build/dsm3-sanitized --target genesys_test_agents genesys_public_consultation -j 4
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 LSAN_OPTIONS=exitcode=23 \
  ctest --test-dir build/dsm3-sanitized -L abm --output-on-failure
```

The example builder is `smarts/Agents/PublicConsultation.cpp`. O invites A and B;
the voters contribute +1 and -1 and reply exactly once. All three use the same
stateless `PublicConsultationBehavior` with role/vote in separate private worlds.
`registerPublicConsultationPlugins` registers only the plugins used by the example;
it does not require R, Octave or other optional plugin runtimes.

| Published round | Votes | Pending messages | Result |
| --- | --- | --- | --- |
| 1 | 0 | 2 invitations | pending |
| 2 | 2 | 2 replies | pending |
| 3 | 2 | 0 | tie |
| 4 | 2 | 0 | tie (no-op completion) |

The optional JSONL file contains schema version, epoch, simulated time, before/after
worlds and environment, pending message envelopes, and a final status record. Check
the process exit code and final status before using a run as evidence. Detailed
kernel counters, additional behavior models, spatial environments and LLM adapters
are DSM4/extensions; no provider integration is introduced by DSM3.

## Validation

`test_agents.cpp` covers order invariance, k+1 delivery, independent worlds,
same-time activations, bounds/overflow, exclusive conflicts, malformed messages,
late exceptions/allocation failure, reentry, observer failure, modal token identity,
two replications and restart, concrete-type persistence, malformed load preservation,
save atomicity, plugin discovery and fatal/user-stop classification. The independent
example is also registered with CTest under the `abm` label.

Run the existing graph, modal, persistence, plugin and runtime regressions whenever
changing the shared hooks. A passing functional suite does not establish large
population capacity, correctness of arbitrary user-written behavior, or the
scientific validity of a model built on the infrastructure.

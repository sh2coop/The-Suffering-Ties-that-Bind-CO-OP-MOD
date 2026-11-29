// [local change, The Suffering: Ties That Bind] The critical-section gate.
//
// The console has one processor: while a thread is between an EnterCriticalSection and its LeaveCriticalSection no
// other thread runs, unless the first one waits for something, or its time slice ends, or an interrupt wakes a
// thread of higher priority. Titles lean on that. This game's main thread takes the resource table lock (0x3986AC,
// in 0x185E50) and then the pending-load lock (0x398A44, in 0x18A9A0), while its loader takes them the other way
// round (0x1904C0 holds 0x398A44 and calls 0x192E10, which takes 0x3986AC); tools\lockorder.py finds eight such
// pairs in the image. On a PC's many processors the two threads really run at once, each takes its first lock,
// and each then waits for the other for good: about one level load in six to ten froze.
//
// The gate brings the console's rule back for exactly that case: of the threads that are inside a critical section
// of the title, one runs at a time. A thread takes the gate when it enters its first critical section and gives it
// back when it has left its last one; it also gives it up while it waits, sleeps or reads a file inside a critical
// section, as the console would switch to another thread there. It goes to the waiting threads in the order they
// asked, so a thread that enters and leaves sections in a tight loop cannot keep the others out. Code outside
// critical sections is not held back: the title's threads keep their own processors.
//
// The wait for the gate is bounded (3 ms). The title's critical sections last microseconds, but its main thread
// also sits inside one in a loop that only reads memory (0x15E7C2: while the resource's state is "loading",
// look again) until the file thread, which needs a critical section of its own, has finished the load. On the
// console the file thread has the higher priority (SetThreadPriority +1 at 0x1E71D1) and cuts in. Here a thread
// that has waited 3 ms goes ahead without the gate, and nobody waits again for that same stay of the holder. So
// the gate can delay a thread by 3 ms at most and can never stop the game by itself; in the worst case the
// threads run as they would without it. Each such case is counted in the log ("gate: thread ... goes ahead").
//
// Why not one processor for all title threads (tried first): Windows lends a real-time thread's priority to the
// owner of a lock that thread waits for (heap, loader and runtime locks; the sound threads are real-time). The
// main thread got 24 that way while it sat in a loop that never pauses (0x15E890, waiting for a load), and with
// every title thread on its processor nothing else of the title ever ran again: the start-up hang.
//
// Turns (2026-11-29). The gate above left one thing open: outside critical sections the title's threads still ran at
// the same moment, and the title leans on the one processor there too. Its file thread does not only read: when a
// file is in, it calls the game's own "my data is here" routines, which start the sounds that waited for it, put
// textures in place and so on, with no lock, because on the console nothing else runs meanwhile (that thread has
// the higher priority and runs until it waits again). On a PC the main thread runs the same game code at the same
// moment. The crash of the creature test runs was that: both threads started a sound with a rumble effect in the
// same instant, both found the list of running rumble effects full and made it longer (0x1CDB20, 0x178B60); one
// moved the list and gave its memory back, the other made the memory that had been given back "longer" and wrote on
// into it, and the heap fell over its own headers a moment later.
// So, unless switched off (setting thread_turns = false, or S2_TURNS=0 for a test), a title thread has the gate for
// all its running, not only inside critical sections: it takes it when it begins and gives it up only where it
// stands still, in a wait, a sleep, a file read, a wait for the vertical blank, and the main thread at the end of
// each frame (the swap, where it waits for the frame before and for the frame's time). One title thread runs at a
// time, and a thread is only ever let in where the other has come to a stop of its own, never in the middle of its
// work (the console lets the file thread in between any two instructions; this is the stricter rule).
// The waits are bounded as before, only longer: a thread that wants the gate waits 100 ms for its holder, then goes
// ahead without it for one stretch of its work and says so in the log, with where the holder was; after three such
// waits for one and the same stay of the holder it waits no more. A thread that went ahead is waited for in turn:
// whoever takes the gate next, and the main thread when it comes back from a wait for the render thread inside
// the D3D layer (the one place it stands still for long with the gate in hand), lets that stretch come to its stop
// before the title's code runs on. So turns cannot stop the game either; at worst
// the threads run as they did.
// The main thread's own waits for the file thread that never pause give their turn up (GateYield): the thirteen
// loops "while this resource's state is 'loading', look again" (tools\spinloops.py lists them; each has a [[hook]]
// in config\game.toml that calls GameWaitsForLoad, src\game\loads.cpp), and the loop that asks again and again
// whether a screen's resources are in (0x15E890, through the hook of 0x13E890). Without that the file thread went
// ahead after its 3 ms and was still in the middle of a resource's "my data is here" when the main thread, let go by
// that resource's new state, ran on beside it.
// In its long frames (a level's start takes seconds) the main thread also offers its turn each time it is about to
// make an object (GateOffer, from the hook of 0x18C370 in src\game\coop.cpp): a place between two pieces of work.
#pragma once

namespace kernel {

void GateEnterSection();  // before a critical section is entered
void GateLeaveSection();  // after one is left
bool GateTryEnterSection();           // for RtlTryEnterCriticalSection: call before the try...
void GateTryFailed(bool took_gate);   // ...and this if the try failed
// The thread is about to block inside a critical section: another thread may use the gate meanwhile. Returns
// whether it gave the gate up; GateAfterBlock takes it back (never call that while holding a runtime lock that a
// thread inside a critical section may ask for).
bool GateBeforeBlock();
void GateAfterBlock();
// The calling thread is in a loop of the title's that waits for another of its threads without ever pausing (the
// main thread's "look again whether this resource is still loading"): any thread that wants the gate has it now,
// and the caller takes it back when that thread comes to a stop.
void GateYield();
// The calling thread is at a place between two pieces of its work where a title thread of higher priority may as
// well come in (the main thread about to make an object, in a frame that takes long): if one is waiting for the
// gate it gets it now, and the caller goes on when that thread has come to a stop. Nothing when no such thread
// waits, or without turns.
void GateOffer();
// The calling thread comes back from a long wait inside the runtime during which it kept the gate (the D3D layer's
// waits for the render thread): if another thread went ahead without the gate meanwhile, that one's stretch of work
// is let finish first. Nothing otherwise.
void GateSettle();
// A title thread begins: where the threads take turns (above) it takes the gate for all its running.
void GateThreadStart();
void GateThreadExit();
int GateDepth();  // critical sections the calling thread is inside

struct GateBlocking {
    bool out = GateBeforeBlock();
    ~GateBlocking() {
        if (out) GateAfterBlock();
    }
};
// The same for a routine that gives the gate up part of the way through and takes it back at its very end (declare
// it before any lock the routine holds: the gate is taken back after that lock is let go).
// GateSettle at a routine's very end (declare it before any lock the routine holds).
struct GateSettleLater {
    ~GateSettleLater() { GateSettle(); }
};
struct GateBlockingLater {
    bool out = false;
    void Out() {
        if (!out) out = GateBeforeBlock();
    }
    ~GateBlockingLater() {
        if (out) GateAfterBlock();
    }
};

}  // namespace kernel

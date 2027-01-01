package com.sazeri.thumbmesh.core

/** Enqueue an absolute preview. Only the newest value in a pending batch is drawn. */
internal class PreviewQueue(private val enqueue: (() -> Unit) -> Unit) {
    private class Batch(var action: () -> Unit)
    private var pending: Batch? = null

    @Synchronized
    fun submit(action: () -> Unit) {
        val previous = pending
        if (previous != null) {
            previous.action = action
            return
        }
        val batch = Batch(action)
        pending = batch
        enqueue {
            val draw = synchronized(this) {
                if (pending === batch) pending = null
                batch.action
            }
            draw()
        }
    }

    // Called on the input thread before submitting a commit or cancel to the
    // same FIFO. A later gesture must never replace the last pre-commit value.
    @Synchronized
    fun closeBatch() { pending = null }
}

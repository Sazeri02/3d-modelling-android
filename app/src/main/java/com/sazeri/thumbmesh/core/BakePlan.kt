package com.sazeri.thumbmesh.core

internal enum class BakeBlock { Disabled, MissingOperand, Cycle, Failed }
internal data class BakeStep(val modifier: ModifierDto, val blocked: BakeBlock?)
internal data class BakePlan(val objectId: Int, val revision: Long, val steps: List<BakeStep>) {
    val allowed get() = steps.isNotEmpty() && steps.none { it.blocked != null }
    val lastId get() = steps.last().modifier.id
}

internal fun SceneSummary.bakePlan(id: Int): BakePlan? {
    val end = activeModifiers.indexOfFirst { it.id == id }
    if (end < 0 || activeObjectId == 0) return null
    val steps = activeModifiers.take(end + 1).map { mod ->
        val reason = when {
            !mod.enabled -> BakeBlock.Disabled
            mod.circularDependency -> BakeBlock.Cycle
            mod.type == ModifierType.Boolean &&
                (mod.intB == activeObjectId || objects.none { it.id == mod.intB }) -> BakeBlock.MissingOperand
            mod.evaluationFailed -> BakeBlock.Failed
            else -> null
        }
        BakeStep(mod, reason)
    }
    return BakePlan(activeObjectId, revision, steps)
}

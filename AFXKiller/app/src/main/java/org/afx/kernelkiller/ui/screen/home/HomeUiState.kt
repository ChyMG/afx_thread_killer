package org.afx.kernelkiller.ui.screen.home

import androidx.compose.runtime.Immutable
import org.afx.kernelkiller.data.ModuleSnapshot

@Immutable
data class HomeUiState(
    val snapshot: ModuleSnapshot = ModuleSnapshot(),
    val loading: Boolean = true,
)

@Immutable
data class HomeActions(
    val onStatusClick: () -> Unit,
    val onRefresh: () -> Unit,
    val onOpenUrl: (String) -> Unit,
)

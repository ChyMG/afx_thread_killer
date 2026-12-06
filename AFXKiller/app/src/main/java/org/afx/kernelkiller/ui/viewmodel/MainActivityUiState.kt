package org.afx.kernelkiller.ui.viewmodel

import androidx.compose.runtime.Immutable
import org.afx.kernelkiller.ui.UiMode
import org.afx.kernelkiller.ui.theme.AppSettings

@Immutable
data class MainActivityUiState(
    val appSettings: AppSettings,
    val pageScale: Float,
    val enableBlur: Boolean,
    val enableFloatingBottomBar: Boolean,
    val enableFloatingBottomBarBlur: Boolean,
    val enableSwipeDismiss: Boolean,
    val pagerInterceptionMode: Int,
    val uiMode: UiMode,
)

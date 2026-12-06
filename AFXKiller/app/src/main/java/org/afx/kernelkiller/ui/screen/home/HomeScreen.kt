package org.afx.kernelkiller.ui.screen.home

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel
import kotlinx.coroutines.launch
import org.afx.kernelkiller.R
import org.afx.kernelkiller.data.AfxRepository
import org.afx.kernelkiller.data.ModuleStatus
import org.afx.kernelkiller.ui.navigation3.Navigator
import org.afx.kernelkiller.ui.navigation3.Route
import org.afx.kernelkiller.ui.viewmodel.HomeViewModel
import top.yukonga.miuix.kmp.basic.ButtonDefaults
import top.yukonga.miuix.kmp.basic.TextButton
import top.yukonga.miuix.kmp.overlay.OverlayDialog

@Composable
fun HomePager(
    navigator: Navigator,
    bottomInnerPadding: Dp,
    isCurrentPage: Boolean = true,
) {
    val viewModel = viewModel<HomeViewModel>()
    val uiState by viewModel.uiState.collectAsStateWithLifecycle()
    val uriHandler = LocalUriHandler.current
    val scope = rememberCoroutineScope()
    var resumedOnce by rememberSaveable { mutableStateOf(false) }
    var showRootDialog by remember { mutableStateOf(false) }

    LaunchedEffect(isCurrentPage) {
        if (isCurrentPage) viewModel.refresh()
    }
    LifecycleResumeEffect(Unit) {
        if (resumedOnce && isCurrentPage) viewModel.refresh()
        resumedOnce = true
        onPauseOrDispose { }
    }

    val actions = HomeActions(
        onStatusClick = {
            if (uiState.snapshot.status == ModuleStatus.NO_ROOT) {
                showRootDialog = true
            } else {
                navigator.push(Route.ManualLoad)
            }
        },
        onOpenUrl = uriHandler::openUri,
    )

    HomePagerMiuix(
        state = uiState,
        actions = actions,
        bottomInnerPadding = bottomInnerPadding,
    )

    if (showRootDialog) {
        OverlayDialog(
            show = true,
            title = stringResource(R.string.root_permission_title),
            summary = stringResource(R.string.root_permission_summary),
            onDismissRequest = { showRootDialog = false },
            content = {
                Row(horizontalArrangement = Arrangement.Center) {
                    TextButton(
                        text = stringResource(android.R.string.cancel),
                        onClick = { showRootDialog = false },
                        modifier = Modifier.weight(1f),
                    )
                    Spacer(Modifier.width(16.dp))
                    TextButton(
                        text = stringResource(R.string.root_permission_grant),
                        onClick = {
                            showRootDialog = false
                            scope.launch {
                                if (AfxRepository.requestRoot()) {
                                    viewModel.refresh()
                                }
                            }
                        },
                        modifier = Modifier.weight(1f),
                        colors = ButtonDefaults.textButtonColorsPrimary(),
                    )
                }
            },
        )
    }
}

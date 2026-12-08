package org.afx.kernelkiller.ui.screen.home

import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.Dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import org.afx.kernelkiller.R
import org.afx.kernelkiller.data.AfxRepository
import org.afx.kernelkiller.data.ModuleStatus
import org.afx.kernelkiller.ui.LocalUiMode
import org.afx.kernelkiller.ui.UiMode
import org.afx.kernelkiller.ui.component.dialog.rememberConfirmDialog
import org.afx.kernelkiller.ui.navigation3.Navigator
import org.afx.kernelkiller.ui.navigation3.Route
import org.afx.kernelkiller.ui.viewmodel.HomeViewModel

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
    val rootDialog = rememberConfirmDialog(
        onConfirm = {
            scope.launch {
                if (AfxRepository.requestRoot()) {
                    viewModel.refresh()
                }
            }
        }
    )
    val rootTitle = stringResource(R.string.root_permission_title)
    val rootSummary = stringResource(R.string.root_permission_summary)
    val rootGrant = stringResource(R.string.root_permission_grant)
    val cancel = stringResource(android.R.string.cancel)

    LaunchedEffect(isCurrentPage) {
        if (isCurrentPage) {
            while (isActive) {
                viewModel.refresh()
                delay(2_000)
            }
        }
    }
    LifecycleResumeEffect(Unit) {
        if (resumedOnce && isCurrentPage) viewModel.refresh()
        resumedOnce = true
        onPauseOrDispose { }
    }

    val actions = HomeActions(
        onRefresh = { viewModel.refresh() },
        onStatusClick = {
            if (uiState.snapshot.status == ModuleStatus.NO_ROOT) {
                rootDialog.showConfirm(
                    title = rootTitle,
                    content = rootSummary,
                    confirm = rootGrant,
                    dismiss = cancel,
                )
            } else {
                navigator.push(Route.ManualLoad)
            }
        },
        onOpenUrl = uriHandler::openUri,
    )

    when (LocalUiMode.current) {
        UiMode.Miuix -> HomePagerMiuix(
            state = uiState,
            actions = actions,
            bottomInnerPadding = bottomInnerPadding,
        )

        UiMode.Material -> HomePagerMaterial(
            state = uiState,
            actions = actions,
            bottomInnerPadding = bottomInnerPadding,
        )
    }
}

package org.afx.kernelkiller.ui.screen.manual

import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.add
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.systemBars
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Extension
import androidx.compose.material3.Button
import androidx.compose.material3.LargeFlexibleTopAppBar
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.material3.rememberTopAppBarState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.compose.ui.graphics.graphicsLayer
import kotlinx.coroutines.launch
import org.afx.kernelkiller.R
import org.afx.kernelkiller.data.AfxNotifications
import org.afx.kernelkiller.data.AfxRepository
import org.afx.kernelkiller.data.LoadResult
import org.afx.kernelkiller.data.ModuleSnapshot
import org.afx.kernelkiller.data.ModuleStatus
import org.afx.kernelkiller.ui.LocalUiMode
import org.afx.kernelkiller.ui.UiMode
import org.afx.kernelkiller.ui.component.dialog.rememberConfirmDialog
import org.afx.kernelkiller.ui.component.material.SegmentedColumn
import org.afx.kernelkiller.ui.component.material.SegmentedListItem
import org.afx.kernelkiller.ui.component.material.TopBarBackButton
import org.afx.kernelkiller.ui.component.miuix.WarningCard
import org.afx.kernelkiller.ui.navigation3.LocalNavigator
import org.afx.kernelkiller.ui.theme.LocalEnableBlur
import org.afx.kernelkiller.ui.util.BlurredBar
import org.afx.kernelkiller.ui.util.rememberBlurBackdrop
import top.yukonga.miuix.kmp.basic.BasicComponent
import top.yukonga.miuix.kmp.basic.Card
import top.yukonga.miuix.kmp.basic.Icon
import top.yukonga.miuix.kmp.basic.IconButton
import top.yukonga.miuix.kmp.basic.MiuixScrollBehavior
import top.yukonga.miuix.kmp.basic.Scaffold as MiuixScaffold
import top.yukonga.miuix.kmp.basic.Text as MiuixText
import top.yukonga.miuix.kmp.basic.TextButton as MiuixTextButton
import top.yukonga.miuix.kmp.basic.TopAppBar
import top.yukonga.miuix.kmp.blur.layerBackdrop
import top.yukonga.miuix.kmp.icon.MiuixIcons
import top.yukonga.miuix.kmp.icon.extended.Back
import top.yukonga.miuix.kmp.theme.MiuixTheme
import top.yukonga.miuix.kmp.theme.MiuixTheme.colorScheme
import top.yukonga.miuix.kmp.utils.overScrollVertical
import top.yukonga.miuix.kmp.utils.scrollEndHaptic

private enum class LoadTarget { KO, KPM }

private data class ManualActions(
    val onToggleKo: () -> Unit,
    val onToggleKpm: () -> Unit,
    val onGrantRoot: () -> Unit,
)

@Composable
fun ManualLoadScreen() {
    val navigator = LocalNavigator.current
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var snapshot by remember { mutableStateOf(ModuleSnapshot()) }
    var busy by remember { mutableStateOf<LoadTarget?>(null) }
    var result by remember { mutableStateOf<LoadResult?>(null) }
    var loaded by remember { mutableStateOf(false) }
    val noRoot = snapshot.status == ModuleStatus.NO_ROOT
    val rootDialog = rememberConfirmDialog(
        onConfirm = {
            scope.launch {
                if (AfxRepository.requestRoot()) {
                    snapshot = AfxRepository.snapshot()
                }
            }
        }
    )
    val rootTitle = stringResource(R.string.root_permission_title)
    val rootSummary = stringResource(R.string.root_permission_summary)
    val rootGrant = stringResource(R.string.root_permission_grant)
    val cancel = stringResource(android.R.string.cancel)
    val permissionLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { }

    LaunchedEffect(Unit) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU &&
            context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) !=
            PackageManager.PERMISSION_GRANTED
        ) {
            permissionLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
        }
        snapshot = AfxRepository.snapshot()
        loaded = true
    }

    fun runOperation(target: LoadTarget, unload: Boolean) {
        if (busy != null) return
        if (!unload) {
            if (target == LoadTarget.KO && snapshot.kpmLoaded) {
                result = LoadResult(false, "KPM 已加载，请先卸载 KPM")
                return
            }
            if (target == LoadTarget.KPM && snapshot.koLoaded) {
                result = LoadResult(false, "KO 已加载，请先卸载 KO")
                return
            }
        }
        busy = target
        result = null
        scope.launch {
            val operationResult = when {
                unload && target == LoadTarget.KO -> AfxRepository.unloadKo()
                unload && target == LoadTarget.KPM -> AfxRepository.unloadKpm()
                target == LoadTarget.KO -> AfxRepository.loadKo()
                else -> AfxRepository.loadKpm()
            }
            AfxNotifications.showResult(
                context = context,
                result = operationResult,
                successText = if (unload) "卸载成功" else "加载成功",
                failureText = if (unload) "卸载失败" else "加载失败",
            )
            result = operationResult
            snapshot = AfxRepository.snapshot()
            busy = null
        }
    }

    val actions = ManualActions(
        onToggleKo = {
            runOperation(LoadTarget.KO, unload = snapshot.koLoaded)
        },
        onToggleKpm = {
            runOperation(LoadTarget.KPM, unload = snapshot.kpmLoaded)
        },
        onGrantRoot = {
            scope.launch {
                if (AfxRepository.requestRoot()) {
                    snapshot = AfxRepository.snapshot()
                } else {
                    rootDialog.showConfirm(
                        title = rootTitle,
                        content = rootSummary,
                        confirm = rootGrant,
                        dismiss = cancel,
                    )
                }
            }
        },
    )

    when (LocalUiMode.current) {
        UiMode.Miuix -> ManualLoadMiuix(loaded, snapshot, busy, result, actions)
        UiMode.Material -> ManualLoadMaterial(loaded, snapshot, busy, result, actions)
    }
}

@Composable
private fun ManualLoadMiuix(
    loaded: Boolean,
    snapshot: ModuleSnapshot,
    busy: LoadTarget?,
    result: LoadResult?,
    actions: ManualActions,
) {
    val navigator = LocalNavigator.current
    val scrollBehavior = MiuixScrollBehavior()
    val backdrop = rememberBlurBackdrop(LocalEnableBlur.current)
    val barColor = if (backdrop != null) Color.Transparent else MiuixTheme.colorScheme.surface
    val koBlocked = snapshot.kpmLoaded && !snapshot.koLoaded
    val kpmBlocked = snapshot.koLoaded && !snapshot.kpmLoaded
    MiuixScaffold(
        topBar = {
            BlurredBar(backdrop) {
                TopAppBar(
                    color = barColor,
                    title = stringResource(R.string.manual_load_title),
                    navigationIcon = {
                        IconButton(onClick = { navigator.pop() }) {
                            val layoutDirection = LocalLayoutDirection.current
                            Icon(
                                imageVector = MiuixIcons.Back,
                                contentDescription = null,
                                modifier = Modifier.graphicsLayer {
                                    if (layoutDirection == LayoutDirection.Rtl) scaleX = -1f
                                },
                                tint = MiuixTheme.colorScheme.onBackground,
                            )
                        }
                    },
                    scrollBehavior = scrollBehavior,
                )
            }
        },
        popupHost = { },
        contentWindowInsets = WindowInsets.systemBars.add(WindowInsets.displayCutout)
            .only(WindowInsetsSides.Horizontal),
    ) { innerPadding ->
        Box(modifier = if (backdrop != null) Modifier.layerBackdrop(backdrop) else Modifier) {
            LazyColumn(
                modifier = Modifier
                    .fillMaxHeight()
                    .scrollEndHaptic()
                    .overScrollVertical()
                    .nestedScroll(scrollBehavior.nestedScrollConnection)
                    .padding(horizontal = 12.dp),
                contentPadding = innerPadding,
                overscrollEffect = null,
            ) {
                item {
                    Column(modifier = Modifier.padding(vertical = 12.dp)) {
                        MiuixText(
                            text = stringResource(R.string.manual_load_summary),
                            color = colorScheme.onSurfaceVariantSummary,
                            modifier = Modifier.padding(horizontal = 4.dp, vertical = 4.dp),
                        )
                        Spacer(Modifier.height(8.dp))
                        if (!loaded) {
                            WarningCard(message = stringResource(R.string.processing))
                        } else if (snapshot.status == ModuleStatus.NO_ROOT) {
                            Card(modifier = Modifier.fillMaxWidth()) {
                                BasicComponent(
                                    title = stringResource(R.string.home_status_no_root),
                                    summary = stringResource(R.string.root_permission_summary),
                                    endActions = {
                                        MiuixTextButton(
                                            text = stringResource(R.string.root_permission_grant),
                                            onClick = actions.onGrantRoot,
                                        )
                                    },
                                )
                            }
                        } else {
                            Card(modifier = Modifier.fillMaxWidth()) {
                                LoadRowMiuix(
                                    icon = Icons.Filled.Extension,
                                    title = stringResource(R.string.manual_load_ko),
                                    summary = stringResource(
                                        R.string.manual_load_ko_summary,
                                        snapshot.kmi.ifBlank { "—" },
                                        if (snapshot.koLoaded) stringResource(R.string.loaded) else stringResource(R.string.not_loaded),
                                    ) + if (koBlocked) "\n" + stringResource(R.string.manual_blocked_kpm) else "",
                                    loaded = snapshot.koLoaded,
                                    enabled = snapshot.koLoaded || !snapshot.kpmLoaded,
                                    loading = busy == LoadTarget.KO,
                                    onClick = actions.onToggleKo,
                                )
                            }
                            Spacer(Modifier.height(12.dp))
                            Card(modifier = Modifier.fillMaxWidth()) {
                                LoadRowMiuix(
                                    icon = Icons.Filled.Extension,
                                    title = stringResource(R.string.manual_load_kpm),
                                    summary = stringResource(
                                        R.string.manual_load_kpm_summary,
                                        if (snapshot.kpmLoaded) stringResource(R.string.loaded) else stringResource(R.string.not_loaded),
                                    ) + if (kpmBlocked) "\n" + stringResource(R.string.manual_blocked_ko) else "",
                                    loaded = snapshot.kpmLoaded,
                                    enabled = snapshot.kpmLoaded || !snapshot.koLoaded,
                                    loading = busy == LoadTarget.KPM,
                                    onClick = actions.onToggleKpm,
                                )
                            }
                            ResultMiuix(result)
                        }
                        Spacer(Modifier.height(24.dp))
                    }
                }
            }
        }
    }
}

@Composable
private fun LoadRowMiuix(
    icon: ImageVector,
    title: String,
    summary: String,
    loaded: Boolean,
    enabled: Boolean,
    loading: Boolean,
    onClick: () -> Unit,
) {
    BasicComponent(
        title = title,
        summary = summary,
        startAction = {
            Icon(
                imageVector = icon,
                contentDescription = null,
                modifier = Modifier.padding(end = 12.dp),
                tint = colorScheme.onBackground,
            )
        },
        endActions = {
            MiuixTextButton(
                text = when {
                    loading -> stringResource(R.string.loading)
                    loaded -> stringResource(R.string.unload)
                    else -> stringResource(R.string.load)
                },
                onClick = onClick,
                enabled = enabled && !loading,
            )
        },
    )
}

@Composable
private fun ResultMiuix(result: LoadResult?) {
    if (result == null) return
    Spacer(Modifier.height(16.dp))
    MiuixText(
        text = if (result.success) stringResource(R.string.load_success) else stringResource(R.string.load_failed),
        color = if (result.success) colorScheme.primary else colorScheme.error,
        fontWeight = FontWeight.Medium,
        modifier = Modifier.padding(horizontal = 4.dp),
    )
    if (result.output.isNotBlank()) {
        MiuixText(
            text = result.output,
            color = colorScheme.onSurfaceVariantSummary,
            modifier = Modifier.padding(start = 4.dp, top = 4.dp, end = 4.dp),
        )
    }
}

@Composable
private fun ManualLoadMaterial(
    loaded: Boolean,
    snapshot: ModuleSnapshot,
    busy: LoadTarget?,
    result: LoadResult?,
    actions: ManualActions,
) {
    val navigator = LocalNavigator.current
    val scrollBehavior = TopAppBarDefaults.exitUntilCollapsedScrollBehavior(rememberTopAppBarState())
    val koBlocked = snapshot.kpmLoaded && !snapshot.koLoaded
    val kpmBlocked = snapshot.koLoaded && !snapshot.kpmLoaded
    Scaffold(
        topBar = {
            LargeFlexibleTopAppBar(
                title = { Text(stringResource(R.string.manual_load_title)) },
                navigationIcon = { TopBarBackButton(onClick = { navigator.pop() }) },
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = MaterialTheme.colorScheme.surface,
                    scrolledContainerColor = MaterialTheme.colorScheme.surface,
                ),
                windowInsets = WindowInsets.safeDrawing.only(WindowInsetsSides.Top + WindowInsetsSides.Horizontal),
                scrollBehavior = scrollBehavior,
            )
        },
        contentWindowInsets = WindowInsets.safeDrawing.only(WindowInsetsSides.Top + WindowInsetsSides.Horizontal),
    ) { paddingValues ->
        Column(
            modifier = Modifier
                .padding(paddingValues)
                .nestedScroll(scrollBehavior.nestedScrollConnection)
                .verticalScroll(androidx.compose.foundation.rememberScrollState())
                .padding(horizontal = 16.dp),
        ) {
            Spacer(Modifier.height(12.dp))
            Text(
                text = stringResource(R.string.manual_load_summary),
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            Spacer(Modifier.height(16.dp))
            if (!loaded) {
                Text(stringResource(R.string.processing))
            } else if (snapshot.status == ModuleStatus.NO_ROOT) {
                androidx.compose.material3.Card(modifier = Modifier.fillMaxWidth()) {
                    Column(modifier = Modifier.padding(16.dp)) {
                        Text(
                            text = stringResource(R.string.home_status_no_root),
                            style = MaterialTheme.typography.titleMedium,
                        )
                        Text(
                            text = stringResource(R.string.root_permission_summary),
                            style = MaterialTheme.typography.bodyMedium,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            modifier = Modifier.padding(top = 4.dp),
                        )
                        Button(
                            onClick = actions.onGrantRoot,
                            modifier = Modifier.padding(top = 12.dp),
                        ) {
                            Text(stringResource(R.string.root_permission_grant))
                        }
                    }
                }
            } else {
                SegmentedColumn(
                    content = listOf(
                        {
                            ManualRowMaterial(
                                title = stringResource(R.string.manual_load_ko),
                                summary = stringResource(
                                    R.string.manual_load_ko_summary,
                                    snapshot.kmi.ifBlank { "—" },
                                    if (snapshot.koLoaded) stringResource(R.string.loaded) else stringResource(R.string.not_loaded),
                                ) + if (koBlocked) "\n" + stringResource(R.string.manual_blocked_kpm) else "",
                                loaded = snapshot.koLoaded,
                                enabled = snapshot.koLoaded || !snapshot.kpmLoaded,
                                loading = busy == LoadTarget.KO,
                                onClick = actions.onToggleKo,
                            )
                        },
                        {
                            ManualRowMaterial(
                                title = stringResource(R.string.manual_load_kpm),
                                summary = stringResource(
                                    R.string.manual_load_kpm_summary,
                                    if (snapshot.kpmLoaded) stringResource(R.string.loaded) else stringResource(R.string.not_loaded),
                                ) + if (kpmBlocked) "\n" + stringResource(R.string.manual_blocked_ko) else "",
                                loaded = snapshot.kpmLoaded,
                                enabled = snapshot.kpmLoaded || !snapshot.koLoaded,
                                loading = busy == LoadTarget.KPM,
                                onClick = actions.onToggleKpm,
                            )
                        },
                    ),
                )
                ResultMaterial(result)
            }
            Spacer(Modifier.height(24.dp))
        }
    }
}

@Composable
private fun ManualRowMaterial(
    title: String,
    summary: String,
    loaded: Boolean,
    enabled: Boolean,
    loading: Boolean,
    onClick: () -> Unit,
) {
    SegmentedListItem(
        headlineContent = { Text(title) },
        supportingContent = { Text(summary) },
        leadingContent = {
            androidx.compose.material3.Icon(
                imageVector = Icons.Filled.Extension,
                contentDescription = null,
            )
        },
        trailingContent = {
            TextButton(onClick = onClick, enabled = enabled && !loading) {
                Text(
                    when {
                        loading -> stringResource(R.string.loading)
                        loaded -> stringResource(R.string.unload)
                        else -> stringResource(R.string.load)
                    }
                )
            }
        },
    )
}

@Composable
private fun ResultMaterial(result: LoadResult?) {
    if (result == null) return
    Spacer(Modifier.height(16.dp))
    Text(
        text = if (result.success) stringResource(R.string.load_success) else stringResource(R.string.load_failed),
        color = if (result.success) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.error,
        fontWeight = FontWeight.Medium,
    )
    if (result.output.isNotBlank()) {
        Text(
            text = result.output,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            modifier = Modifier.padding(top = 4.dp),
        )
    }
}

package org.afx.kernelkiller.ui.screen.config

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.add
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.systemBars
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Extension
import androidx.compose.material.icons.filled.Memory
import androidx.compose.material.icons.filled.Speed
import androidx.compose.material.icons.filled.Tune
import androidx.compose.material3.Button
import androidx.compose.material3.LargeFlexibleTopAppBar
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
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
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import kotlinx.coroutines.launch
import org.afx.kernelkiller.R
import org.afx.kernelkiller.data.AfxRepository
import org.afx.kernelkiller.data.LoadResult
import org.afx.kernelkiller.data.ModuleConfig
import org.afx.kernelkiller.data.ModuleSnapshot
import org.afx.kernelkiller.data.ModuleStatus
import org.afx.kernelkiller.ui.LocalUiMode
import org.afx.kernelkiller.ui.UiMode
import org.afx.kernelkiller.ui.component.dialog.rememberConfirmDialog
import org.afx.kernelkiller.ui.component.material.SegmentedColumn
import org.afx.kernelkiller.ui.component.material.SegmentedDropdownItem
import org.afx.kernelkiller.ui.component.material.SegmentedSwitchItem
import org.afx.kernelkiller.ui.component.miuix.EditText
import org.afx.kernelkiller.ui.theme.LocalEnableBlur
import org.afx.kernelkiller.ui.util.BlurredBar
import org.afx.kernelkiller.ui.util.rememberBlurBackdrop
import top.yukonga.miuix.kmp.basic.BasicComponent
import top.yukonga.miuix.kmp.basic.ButtonDefaults
import top.yukonga.miuix.kmp.basic.Card
import top.yukonga.miuix.kmp.basic.MiuixScrollBehavior
import top.yukonga.miuix.kmp.basic.Scaffold as MiuixScaffold
import top.yukonga.miuix.kmp.basic.TextButton
import top.yukonga.miuix.kmp.basic.Text as MiuixText
import top.yukonga.miuix.kmp.basic.TopAppBar
import top.yukonga.miuix.kmp.blur.layerBackdrop
import top.yukonga.miuix.kmp.preference.OverlayDropdownPreference
import top.yukonga.miuix.kmp.preference.SwitchPreference
import top.yukonga.miuix.kmp.theme.MiuixTheme.colorScheme
import top.yukonga.miuix.kmp.utils.overScrollVertical
import top.yukonga.miuix.kmp.utils.scrollEndHaptic

private data class ConfigActions(
    val onEnforcingChange: (Boolean) -> Unit,
    val onLowMemChange: (Boolean) -> Unit,
    val onCustomModeChange: (Boolean) -> Unit,
    val onIntervalChange: (String) -> Unit,
    val onThreadsChange: (String) -> Unit,
    val onSignalIndexChange: (Int) -> Unit,
    val onZygoteKillsChange: (String) -> Unit,
    val onNativeKillsChange: (String) -> Unit,
    val onReload: () -> Unit,
    val onSave: () -> Unit,
    val onGrantRoot: () -> Unit,
)

@Composable
fun ConfigPager(bottomInnerPadding: Dp) {
    val scope = rememberCoroutineScope()
    var snapshot by remember { mutableStateOf(ModuleSnapshot()) }
    var config by remember { mutableStateOf(ModuleConfig()) }
    var original by remember { mutableStateOf("") }
    var intervalText by remember { mutableStateOf("500") }
    var threadsText by remember { mutableStateOf("2") }
    var result by remember { mutableStateOf<LoadResult?>(null) }
    var saving by remember { mutableStateOf(false) }
    var loaded by remember { mutableStateOf(false) }

    suspend fun reload() {
        snapshot = AfxRepository.snapshot()
        if (snapshot.status != ModuleStatus.NO_ROOT) {
            original = AfxRepository.readConfig()
            val parsed = ModuleConfig.parse(original)
            config = parsed
            intervalText = parsed.customIntervalMs.toString()
            threadsText = parsed.threads.toString()
        }
        loaded = true
    }

    val rootTitle = stringResource(R.string.root_permission_title)
    val rootSummary = stringResource(R.string.root_permission_summary)
    val rootGrant = stringResource(R.string.root_permission_grant)
    val cancel = stringResource(android.R.string.cancel)
    val rootDialog = rememberConfirmDialog(
        onConfirm = {
            scope.launch {
                if (AfxRepository.requestRoot()) {
                    reload()
                }
            }
        }
    )

    LaunchedEffect(Unit) { reload() }
    LifecycleResumeEffect(Unit) {
        if (loaded) scope.launch { reload() }
        onPauseOrDispose { }
    }

    val actions = ConfigActions(
        onEnforcingChange = { config = config.copy(enforcing = it) },
        onLowMemChange = { config = config.copy(lowMemMode = it) },
        onCustomModeChange = { config = config.copy(customMode = it) },
        onIntervalChange = { intervalText = it.filter(Char::isDigit).take(5) },
        onThreadsChange = { threadsText = it.filter(Char::isDigit).take(2) },
        onSignalIndexChange = { index ->
            config = config.copy(
                signal = ModuleConfig.SignalOptions.getOrElse(index) {
                    ModuleConfig.SignalOptions.first()
                }.value
            )
        },
        onZygoteKillsChange = { config = config.copy(zygoteKills = it) },
        onNativeKillsChange = { config = config.copy(nativeKills = it) },
        onReload = { scope.launch { reload() } },
        onSave = {
            if (!saving) {
            saving = true
            scope.launch {
                val normalized = config.copy(
                    customIntervalMs = intervalText.toIntOrNull()?.coerceIn(100, 60000) ?: 500,
                    threads = threadsText.toIntOrNull()?.coerceIn(1, 64) ?: 2,
                )
                val text = ModuleConfig.updateConfigText(original, normalized)
                result = AfxRepository.saveConfig(text, restart = true)
                original = text
                config = normalized
                intervalText = normalized.customIntervalMs.toString()
                threadsText = normalized.threads.toString()
                snapshot = AfxRepository.snapshot()
                saving = false
            }
            }
        },
        onGrantRoot = {
            scope.launch {
                if (AfxRepository.requestRoot()) {
                    reload()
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
        UiMode.Miuix -> ConfigPagerMiuix(snapshot, config, intervalText, threadsText, result, saving, actions, bottomInnerPadding)
        UiMode.Material -> ConfigPagerMaterial(snapshot, config, intervalText, threadsText, result, saving, actions, bottomInnerPadding)
    }
}

@Composable
private fun ConfigPagerMiuix(
    snapshot: ModuleSnapshot,
    config: ModuleConfig,
    intervalText: String,
    threadsText: String,
    result: LoadResult?,
    saving: Boolean,
    actions: ConfigActions,
    bottomInnerPadding: Dp,
) {
    val scrollBehavior = MiuixScrollBehavior()
    val backdrop = rememberBlurBackdrop(LocalEnableBlur.current)
    val barColor = if (backdrop != null) Color.Transparent else colorScheme.surface
    MiuixScaffold(
        topBar = {
            BlurredBar(backdrop) {
                TopAppBar(
                    color = barColor,
                    title = stringResource(R.string.config),
                    scrollBehavior = scrollBehavior,
                )
            }
        },
        popupHost = { },
        contentWindowInsets = WindowInsets.systemBars.add(WindowInsets.displayCutout)
            .only(WindowInsetsSides.Horizontal),
    ) { innerPadding ->
        Box(modifier = if (backdrop != null) Modifier.layerBackdrop(backdrop) else Modifier) {
            androidx.compose.foundation.lazy.LazyColumn(
                modifier = Modifier
                    .fillMaxHeight()
                    .scrollEndHaptic()
                    .overScrollVertical()
                    .nestedScroll(scrollBehavior.nestedScrollConnection)
                    .imePadding()
                    .padding(horizontal = 12.dp),
                contentPadding = innerPadding,
                overscrollEffect = null,
            ) {
                item {
                    Column(modifier = Modifier.padding(vertical = 12.dp)) {
                        if (snapshot.status == ModuleStatus.NO_ROOT) {
                            RootCardMiuix(actions.onGrantRoot)
                        } else {
                            Card(modifier = Modifier.fillMaxWidth()) {
                                SwitchPreference(
                                    title = stringResource(R.string.config_enforcing),
                                    summary = stringResource(R.string.config_enforcing_summary),
                                    checked = config.enforcing,
                                    onCheckedChange = actions.onEnforcingChange,
                                )
                                SwitchPreference(
                                    title = stringResource(R.string.config_low_mem),
                                    summary = stringResource(R.string.config_low_mem_summary),
                                    checked = config.lowMemMode,
                                    onCheckedChange = actions.onLowMemChange,
                                )
                                SwitchPreference(
                                    title = stringResource(R.string.config_custom_mode),
                                    summary = stringResource(R.string.config_custom_mode_summary),
                                    checked = config.customMode,
                                    onCheckedChange = actions.onCustomModeChange,
                                )
                            }
                            Card(modifier = Modifier.padding(top = 12.dp).fillMaxWidth()) {
                                EditText(
                                    title = stringResource(R.string.config_interval),
                                    summary = stringResource(R.string.config_interval_summary),
                                    value = intervalText,
                                    enabled = config.customMode,
                                    onValueChange = actions.onIntervalChange,
                                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
                                )
                                EditText(
                                    title = stringResource(R.string.config_threads),
                                    summary = stringResource(R.string.config_threads_summary),
                                    value = threadsText,
                                    onValueChange = actions.onThreadsChange,
                                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
                                )
                            }
                            Card(modifier = Modifier.padding(top = 12.dp).fillMaxWidth()) {
                                OverlayDropdownPreference(
                                    title = stringResource(R.string.config_signal),
                                    summary = stringResource(R.string.config_signal_summary),
                                    items = ModuleConfig.SignalOptions.map { it.label },
                                    selectedIndex = ModuleConfig.SignalOptions
                                        .indexOfFirst { it.value == config.signal }
                                        .coerceAtLeast(0),
                                    onSelectedIndexChange = actions.onSignalIndexChange,
                                )
                            }
                            Card(modifier = Modifier.padding(top = 12.dp).fillMaxWidth()) {
                                EditText(
                                    title = stringResource(R.string.config_android_targets),
                                    summary = stringResource(R.string.config_targets_summary),
                                    value = config.zygoteKills,
                                    onValueChange = actions.onZygoteKillsChange,
                                )
                                EditText(
                                    title = stringResource(R.string.config_native_targets),
                                    summary = stringResource(R.string.config_targets_summary),
                                    value = config.nativeKills,
                                    onValueChange = actions.onNativeKillsChange,
                                )
                            }
                            ConfigButtonsMiuix(saving, actions)
                            ConfigResultMiuix(result)
                        }
                        Spacer(Modifier.height(bottomInnerPadding))
                    }
                }
            }
        }
    }
}

@Composable
private fun RootCardMiuix(onGrant: () -> Unit) {
    Card(modifier = Modifier.fillMaxWidth()) {
        BasicComponent(
            title = stringResource(R.string.home_status_no_root),
            summary = stringResource(R.string.root_permission_summary),
            endActions = {
                TextButton(
                    text = stringResource(R.string.root_permission_grant),
                    onClick = onGrant,
                )
            },
        )
    }
}

@Composable
private fun ConfigButtonsMiuix(saving: Boolean, actions: ConfigActions) {
    Row(modifier = Modifier.fillMaxWidth().padding(top = 12.dp)) {
        TextButton(
            text = stringResource(R.string.config_reload),
            onClick = actions.onReload,
            modifier = Modifier.weight(1f),
        )
        TextButton(
            text = if (saving) stringResource(R.string.processing) else stringResource(R.string.config_save_restart),
            onClick = actions.onSave,
            modifier = Modifier.weight(1f),
            enabled = !saving,
            colors = ButtonDefaults.textButtonColorsPrimary(),
        )
    }
}

@Composable
private fun ConfigResultMiuix(result: LoadResult?) {
    if (result == null) return
    Spacer(Modifier.height(12.dp))
    MiuixText(
        text = if (result.success) stringResource(R.string.config_saved) else stringResource(R.string.config_save_failed),
        color = if (result.success) colorScheme.primary else colorScheme.error,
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
private fun ConfigPagerMaterial(
    snapshot: ModuleSnapshot,
    config: ModuleConfig,
    intervalText: String,
    threadsText: String,
    result: LoadResult?,
    saving: Boolean,
    actions: ConfigActions,
    bottomInnerPadding: Dp,
) {
    val scrollBehavior = TopAppBarDefaults.exitUntilCollapsedScrollBehavior(rememberTopAppBarState())
    Scaffold(
        topBar = {
            LargeFlexibleTopAppBar(
                title = { Text(stringResource(R.string.config)) },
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
                .imePadding()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 16.dp),
        ) {
            Spacer(Modifier.height(8.dp))
            if (snapshot.status == ModuleStatus.NO_ROOT) {
                RootCardMaterial(actions.onGrantRoot)
            } else {
                SegmentedColumn(
                    modifier = Modifier.padding(vertical = 8.dp),
                    title = stringResource(R.string.config_section_mode),
                    content = listOf(
                        {
                            SegmentedSwitchItem(
                                icon = Icons.Filled.Tune,
                                title = stringResource(R.string.config_enforcing),
                                summary = stringResource(R.string.config_enforcing_summary),
                                checked = config.enforcing,
                                onCheckedChange = actions.onEnforcingChange,
                            )
                        },
                        {
                            SegmentedSwitchItem(
                                icon = Icons.Filled.Memory,
                                title = stringResource(R.string.config_low_mem),
                                summary = stringResource(R.string.config_low_mem_summary),
                                checked = config.lowMemMode,
                                onCheckedChange = actions.onLowMemChange,
                            )
                        },
                        {
                            SegmentedSwitchItem(
                                icon = Icons.Filled.Speed,
                                title = stringResource(R.string.config_custom_mode),
                                summary = stringResource(R.string.config_custom_mode_summary),
                                checked = config.customMode,
                                onCheckedChange = actions.onCustomModeChange,
                            )
                        },
                        {
                            SegmentedDropdownItem(
                                icon = Icons.Filled.Speed,
                                title = stringResource(R.string.config_signal),
                                summary = stringResource(R.string.config_signal_summary),
                                items = ModuleConfig.SignalOptions.map { it.label },
                                selectedIndex = ModuleConfig.SignalOptions
                                    .indexOfFirst { it.value == config.signal }
                                    .coerceAtLeast(0),
                                onItemSelected = actions.onSignalIndexChange,
                            )
                        },
                    ),
                )
                OutlinedTextField(
                    modifier = Modifier.fillMaxWidth(),
                    value = intervalText,
                    onValueChange = actions.onIntervalChange,
                    enabled = config.customMode,
                    label = { Text(stringResource(R.string.config_interval)) },
                    supportingText = { Text(stringResource(R.string.config_interval_summary)) },
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
                    singleLine = true,
                )
                Spacer(Modifier.height(12.dp))
                OutlinedTextField(
                    modifier = Modifier.fillMaxWidth(),
                    value = threadsText,
                    onValueChange = actions.onThreadsChange,
                    label = { Text(stringResource(R.string.config_threads)) },
                    supportingText = { Text(stringResource(R.string.config_threads_summary)) },
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
                    singleLine = true,
                )
                Spacer(Modifier.height(12.dp))
                OutlinedTextField(
                    modifier = Modifier.fillMaxWidth(),
                    value = config.zygoteKills,
                    onValueChange = actions.onZygoteKillsChange,
                    label = { Text(stringResource(R.string.config_android_targets)) },
                    supportingText = { Text(stringResource(R.string.config_targets_summary)) },
                    leadingIcon = { androidx.compose.material3.Icon(Icons.Filled.Extension, contentDescription = null) },
                    singleLine = true,
                )
                Spacer(Modifier.height(12.dp))
                OutlinedTextField(
                    modifier = Modifier.fillMaxWidth(),
                    value = config.nativeKills,
                    onValueChange = actions.onNativeKillsChange,
                    label = { Text(stringResource(R.string.config_native_targets)) },
                    supportingText = { Text(stringResource(R.string.config_targets_summary)) },
                    leadingIcon = { androidx.compose.material3.Icon(Icons.Filled.Extension, contentDescription = null) },
                    singleLine = true,
                )
                Row(
                    modifier = Modifier.fillMaxWidth().padding(vertical = 16.dp),
                    horizontalArrangement = Arrangement.spacedBy(12.dp),
                ) {
                    OutlinedButton(
                        onClick = actions.onReload,
                        modifier = Modifier.weight(1f),
                    ) {
                        Text(stringResource(R.string.config_reload))
                    }
                    Button(
                        onClick = actions.onSave,
                        enabled = !saving,
                        modifier = Modifier.weight(1f),
                    ) {
                        Text(if (saving) stringResource(R.string.processing) else stringResource(R.string.config_save_restart))
                    }
                }
                ConfigResultMaterial(result)
            }
            Spacer(Modifier.height(bottomInnerPadding))
        }
    }
}

@Composable
private fun RootCardMaterial(onGrant: () -> Unit) {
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
                onClick = onGrant,
                modifier = Modifier.padding(top = 12.dp),
            ) {
                Text(stringResource(R.string.root_permission_grant))
            }
        }
    }
}

@Composable
private fun ConfigResultMaterial(result: LoadResult?) {
    if (result == null) return
    Text(
        text = if (result.success) stringResource(R.string.config_saved) else stringResource(R.string.config_save_failed),
        color = if (result.success) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.error,
    )
    if (result.output.isNotBlank()) {
        Text(
            text = result.output,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            modifier = Modifier.padding(top = 4.dp),
        )
    }
}


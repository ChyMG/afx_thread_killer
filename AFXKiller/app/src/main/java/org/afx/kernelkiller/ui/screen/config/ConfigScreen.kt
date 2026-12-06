package org.afx.kernelkiller.ui.screen.config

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
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.systemBars
import androidx.compose.foundation.lazy.LazyColumn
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
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import kotlinx.coroutines.launch
import org.afx.kernelkiller.R
import org.afx.kernelkiller.data.AfxRepository
import org.afx.kernelkiller.data.LoadResult
import org.afx.kernelkiller.data.ModuleSnapshot
import org.afx.kernelkiller.data.ModuleStatus
import org.afx.kernelkiller.ui.theme.LocalEnableBlur
import org.afx.kernelkiller.ui.util.BlurredBar
import org.afx.kernelkiller.ui.util.rememberBlurBackdrop
import top.yukonga.miuix.kmp.basic.BasicComponent
import top.yukonga.miuix.kmp.basic.ButtonDefaults
import top.yukonga.miuix.kmp.basic.Card
import top.yukonga.miuix.kmp.basic.MiuixScrollBehavior
import top.yukonga.miuix.kmp.basic.Scaffold
import top.yukonga.miuix.kmp.basic.Text
import top.yukonga.miuix.kmp.basic.TextButton
import top.yukonga.miuix.kmp.basic.TextField
import top.yukonga.miuix.kmp.basic.TopAppBar
import top.yukonga.miuix.kmp.blur.layerBackdrop
import top.yukonga.miuix.kmp.theme.MiuixTheme
import top.yukonga.miuix.kmp.theme.MiuixTheme.colorScheme
import top.yukonga.miuix.kmp.utils.overScrollVertical
import top.yukonga.miuix.kmp.utils.scrollEndHaptic

@Composable
fun ConfigPager(bottomInnerPadding: Dp) {
    val scope = rememberCoroutineScope()
    val scrollBehavior = MiuixScrollBehavior()
    val backdrop = rememberBlurBackdrop(LocalEnableBlur.current)
    val barColor = if (backdrop != null) Color.Transparent else MiuixTheme.colorScheme.surface
    var snapshot by remember { mutableStateOf(ModuleSnapshot()) }
    var text by remember { mutableStateOf("") }
    var result by remember { mutableStateOf<LoadResult?>(null) }
    var saving by remember { mutableStateOf(false) }
    var loaded by remember { mutableStateOf(false) }

    suspend fun reload() {
        snapshot = AfxRepository.snapshot()
        if (snapshot.status != ModuleStatus.NO_ROOT) {
            text = AfxRepository.readConfig()
        }
        loaded = true
    }

    LaunchedEffect(Unit) { reload() }
    LifecycleResumeEffect(Unit) {
        if (loaded) scope.launch { reload() }
        onPauseOrDispose { }
    }

    Scaffold(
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
                        if (snapshot.status == ModuleStatus.NO_ROOT) {
                            Card(modifier = Modifier.fillMaxWidth()) {
                                BasicComponent(
                                    title = stringResource(R.string.home_status_no_root),
                                    summary = stringResource(R.string.root_permission_summary),
                                    endActions = {
                                        TextButton(
                                            text = stringResource(R.string.root_permission_grant),
                                            onClick = {
                                                scope.launch {
                                                    if (AfxRepository.requestRoot()) {
                                                        reload()
                                                    }
                                                }
                                            },
                                        )
                                    },
                                )
                            }
                        } else {
                            Card(modifier = Modifier.fillMaxWidth()) {
                                Column(modifier = Modifier.padding(16.dp)) {
                                    Text(
                                        text = stringResource(R.string.config_title),
                                        fontWeight = FontWeight.SemiBold,
                                        color = colorScheme.onSurface,
                                    )
                                    Text(
                                        text = stringResource(R.string.config_summary),
                                        color = colorScheme.onSurfaceVariantSummary,
                                        modifier = Modifier.padding(top = 4.dp),
                                    )
                                    Spacer(Modifier.height(12.dp))
                                    TextField(
                                        value = text,
                                        onValueChange = { text = it },
                                        modifier = Modifier
                                            .fillMaxWidth()
                                            .heightIn(min = 300.dp),
                                        maxLines = 24,
                                    )
                                }
                            }
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .padding(top = 12.dp),
                            ) {
                                TextButton(
                                    text = stringResource(R.string.config_reload),
                                    onClick = {
                                        scope.launch { reload() }
                                    },
                                    modifier = Modifier.weight(1f),
                                )
                                TextButton(
                                    text = if (saving) {
                                        stringResource(R.string.processing)
                                    } else {
                                        stringResource(R.string.config_save_restart)
                                    },
                                    onClick = {
                                        if (saving) return@TextButton
                                        saving = true
                                        scope.launch {
                                            result = AfxRepository.saveConfig(text, restart = true)
                                            snapshot = AfxRepository.snapshot()
                                            saving = false
                                        }
                                    },
                                    modifier = Modifier.weight(1f),
                                    enabled = !saving,
                                    colors = ButtonDefaults.textButtonColorsPrimary(),
                                )
                            }
                            val current = result
                            if (current != null) {
                                Spacer(Modifier.height(12.dp))
                                Text(
                                    text = if (current.success) {
                                        stringResource(R.string.config_saved)
                                    } else {
                                        stringResource(R.string.config_save_failed)
                                    },
                                    color = if (current.success) colorScheme.primary else colorScheme.error,
                                    fontWeight = FontWeight.Medium,
                                    modifier = Modifier.padding(horizontal = 4.dp),
                                )
                                if (current.output.isNotBlank()) {
                                    Text(
                                        text = current.output,
                                        color = colorScheme.onSurfaceVariantSummary,
                                        modifier = Modifier.padding(start = 4.dp, top = 4.dp, end = 4.dp),
                                    )
                                }
                            }
                        }
                        Spacer(Modifier.height(bottomInnerPadding))
                    }
                }
            }
        }
    }
}

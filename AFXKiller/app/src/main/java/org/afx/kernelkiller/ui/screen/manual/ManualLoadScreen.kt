package org.afx.kernelkiller.ui.screen.manual

import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.add
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.systemBars
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Extension
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.launch
import org.afx.kernelkiller.R
import org.afx.kernelkiller.data.AfxNotifications
import org.afx.kernelkiller.data.AfxRepository
import org.afx.kernelkiller.data.LoadResult
import org.afx.kernelkiller.data.ModuleSnapshot
import org.afx.kernelkiller.ui.navigation3.LocalNavigator
import org.afx.kernelkiller.ui.theme.LocalEnableBlur
import org.afx.kernelkiller.ui.util.BlurredBar
import org.afx.kernelkiller.ui.util.rememberBlurBackdrop
import top.yukonga.miuix.kmp.basic.BasicComponent
import top.yukonga.miuix.kmp.basic.Card
import top.yukonga.miuix.kmp.basic.Icon
import top.yukonga.miuix.kmp.basic.IconButton
import top.yukonga.miuix.kmp.basic.MiuixScrollBehavior
import top.yukonga.miuix.kmp.basic.Scaffold
import top.yukonga.miuix.kmp.basic.Text
import top.yukonga.miuix.kmp.basic.TextButton
import top.yukonga.miuix.kmp.basic.TopAppBar
import top.yukonga.miuix.kmp.blur.layerBackdrop
import top.yukonga.miuix.kmp.icon.MiuixIcons
import top.yukonga.miuix.kmp.icon.extended.Back
import top.yukonga.miuix.kmp.theme.MiuixTheme
import top.yukonga.miuix.kmp.theme.MiuixTheme.colorScheme
import top.yukonga.miuix.kmp.utils.overScrollVertical
import top.yukonga.miuix.kmp.utils.scrollEndHaptic

@Composable
fun ManualLoadScreen() {
    val navigator = LocalNavigator.current
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val scrollBehavior = MiuixScrollBehavior()
    val backdrop = rememberBlurBackdrop(LocalEnableBlur.current)
    val barColor = if (backdrop != null) Color.Transparent else MiuixTheme.colorScheme.surface
    var snapshot by remember { mutableStateOf(ModuleSnapshot()) }
    var busy by remember { mutableStateOf<LoadTarget?>(null) }
    var result by remember { mutableStateOf<LoadResult?>(null) }
    val noRoot = snapshot.status == org.afx.kernelkiller.data.ModuleStatus.NO_ROOT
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
    }

    fun load(target: LoadTarget) {
        if (busy != null) return
        busy = target
        result = null
        scope.launch {
            val loadResult = when (target) {
                LoadTarget.KO -> AfxRepository.loadKo()
                LoadTarget.KPM -> AfxRepository.loadKpm()
            }
            AfxNotifications.showLoadResult(context, loadResult)
            result = loadResult
            snapshot = AfxRepository.snapshot()
            busy = null
        }
    }

    Scaffold(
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
                        Text(
                            text = stringResource(R.string.manual_load_summary),
                            color = colorScheme.onSurfaceVariantSummary,
                            modifier = Modifier.padding(horizontal = 4.dp, vertical = 4.dp),
                        )
                        Spacer(Modifier.height(8.dp))
                        if (noRoot) {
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
                                                        snapshot = AfxRepository.snapshot()
                                                    }
                                                }
                                            },
                                        )
                                    },
                                )
                            }
                            Spacer(Modifier.height(12.dp))
                        }
                        Card(modifier = Modifier.fillMaxWidth()) {
                            LoadRow(
                                icon = Icons.Filled.Extension,
                                title = stringResource(R.string.manual_load_ko),
                                summary = stringResource(
                                    R.string.manual_load_ko_summary,
                                    snapshot.kmi.ifBlank { "—" },
                                    if (snapshot.koLoaded) {
                                        stringResource(R.string.loaded)
                                    } else {
                                        stringResource(R.string.not_loaded)
                                    },
                                ),
                                loading = busy == LoadTarget.KO,
                                enabled = !noRoot,
                                onClick = { load(LoadTarget.KO) },
                            )
                        }
                        Spacer(Modifier.height(12.dp))
                        Card(modifier = Modifier.fillMaxWidth()) {
                            LoadRow(
                                icon = Icons.Filled.Extension,
                                title = stringResource(R.string.manual_load_kpm),
                                summary = stringResource(
                                    R.string.manual_load_kpm_summary,
                                    if (snapshot.kpmLoaded) {
                                        stringResource(R.string.loaded)
                                    } else {
                                        stringResource(R.string.not_loaded)
                                    },
                                ),
                                loading = busy == LoadTarget.KPM,
                                enabled = !noRoot,
                                onClick = { load(LoadTarget.KPM) },
                            )
                        }
                        if (result != null) {
                            Spacer(Modifier.height(16.dp))
                            Text(
                                text = if (result!!.success) {
                                    stringResource(R.string.load_success)
                                } else {
                                    stringResource(R.string.load_failed)
                                },
                                color = if (result!!.success) {
                                    colorScheme.primary
                                } else {
                                    colorScheme.error
                                },
                                fontWeight = FontWeight.Medium,
                                modifier = Modifier.padding(horizontal = 4.dp),
                            )
                            if (result!!.output.isNotBlank()) {
                                Text(
                                    text = result!!.output,
                                    color = colorScheme.onSurfaceVariantSummary,
                                    modifier = Modifier.padding(start = 4.dp, top = 4.dp, end = 4.dp),
                                )
                            }
                        }
                    }
                }
            }
        }
    }
}

private enum class LoadTarget { KO, KPM }

@Composable
private fun LoadRow(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    title: String,
    summary: String,
    loading: Boolean,
    enabled: Boolean,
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
            TextButton(
                text = if (loading) stringResource(R.string.loading) else stringResource(R.string.load),
                onClick = onClick,
                enabled = enabled && !loading,
            )
        },
    )
}

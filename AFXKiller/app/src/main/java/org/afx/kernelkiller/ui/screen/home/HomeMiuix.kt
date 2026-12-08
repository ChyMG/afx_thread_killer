package org.afx.kernelkiller.ui.screen.home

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
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.systemBars
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.MenuBook
import androidx.compose.material.icons.filled.Bolt
import androidx.compose.material.icons.filled.Dns
import androidx.compose.material.icons.filled.Extension
import androidx.compose.material.icons.filled.Group
import androidx.compose.material.icons.filled.Memory
import androidx.compose.material.icons.filled.Security
import androidx.compose.material.icons.filled.Smartphone
import androidx.compose.material.icons.rounded.Cancel
import androidx.compose.material.icons.rounded.CheckCircleOutline
import androidx.compose.material.icons.rounded.ErrorOutline
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import org.afx.kernelkiller.BuildConfig
import org.afx.kernelkiller.R
import org.afx.kernelkiller.data.ModuleSnapshot
import org.afx.kernelkiller.data.ModuleStatus
import org.afx.kernelkiller.ui.component.WarningLevel
import org.afx.kernelkiller.ui.component.miuix.WarningCard
import org.afx.kernelkiller.ui.theme.LocalEnableBlur
import org.afx.kernelkiller.ui.util.BlurredBar
import org.afx.kernelkiller.ui.util.rememberBlurBackdrop
import top.yukonga.miuix.kmp.basic.Card
import top.yukonga.miuix.kmp.basic.CardDefaults
import top.yukonga.miuix.kmp.basic.Icon
import top.yukonga.miuix.kmp.basic.IconButton
import top.yukonga.miuix.kmp.basic.MiuixScrollBehavior
import top.yukonga.miuix.kmp.basic.Scaffold
import top.yukonga.miuix.kmp.basic.ScrollBehavior
import top.yukonga.miuix.kmp.basic.Text
import top.yukonga.miuix.kmp.basic.TopAppBar
import top.yukonga.miuix.kmp.blur.LayerBackdrop
import top.yukonga.miuix.kmp.blur.layerBackdrop
import top.yukonga.miuix.kmp.icon.MiuixIcons
import top.yukonga.miuix.kmp.icon.extended.Refresh
import top.yukonga.miuix.kmp.preference.ArrowPreference
import top.yukonga.miuix.kmp.theme.MiuixTheme
import top.yukonga.miuix.kmp.theme.MiuixTheme.colorScheme
import top.yukonga.miuix.kmp.utils.overScrollVertical
import top.yukonga.miuix.kmp.utils.PressFeedbackType
import top.yukonga.miuix.kmp.utils.scrollEndHaptic

@Composable
fun HomePagerMiuix(
    state: HomeUiState,
    actions: HomeActions,
    bottomInnerPadding: Dp,
) {
    val scrollBehavior = MiuixScrollBehavior()
    val enableBlur = LocalEnableBlur.current
    val backdrop = rememberBlurBackdrop(enableBlur)
    val blurActive = backdrop != null
    val barColor = if (blurActive) Color.Transparent else colorScheme.surface
    Scaffold(
        topBar = {
            TopBar(
                scrollBehavior = scrollBehavior,
                backdrop = backdrop,
                barColor = barColor,
                onRefresh = actions.onRefresh,
            )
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
                    Column(
                        modifier = Modifier.padding(vertical = 12.dp),
                        horizontalAlignment = Alignment.CenterHorizontally,
                        verticalArrangement = Arrangement.spacedBy(12.dp),
                    ) {
                        if (BuildConfig.IS_PR_BUILD) {
                            WarningCard(
                                message = stringResource(R.string.home_pr_build),
                                level = WarningLevel.Notice,
                            )
                        }
                        StatusCard(state = state, onClick = actions.onStatusClick)
                        if (state.snapshot.status != ModuleStatus.NO_ROOT) {
                            OverviewCard(state = state)
                        }
                        InfoCard(state = state)
                        LearnMoreCard(onOpenUrl = actions.onOpenUrl)
                    }
                    Spacer(Modifier.height(bottomInnerPadding))
                }
            }
        }
    }
}

@Composable
private fun StatusCard(state: HomeUiState, onClick: () -> Unit) {
    val status = state.snapshot.status
    val running = status == ModuleStatus.RUNNING
    val failed = status == ModuleStatus.FAILED
    val noRoot = status == ModuleStatus.NO_ROOT
    val iconColor = when {
        running -> Color(0xFF36D167)
        failed -> Color(0xFFF72727)
        noRoot -> Color(0xFFE5A000)
        else -> Color(0xFF8A8A8A)
    }
    val containerColor = when {
        running -> Color(0xFFDFFAE4)
        failed -> Color(0xFFF8E2E2)
        noRoot -> Color(0xFFFFF3D6)
        else -> Color(0xFFF0F0F0)
    }
    val textColor = Color(0xFF111111)
    val title = when (status) {
        ModuleStatus.RUNNING -> stringResource(R.string.home_status_running)
        ModuleStatus.NO_ROOT -> stringResource(R.string.home_status_no_root)
        ModuleStatus.NOT_INSTALLED -> stringResource(R.string.home_status_not_installed)
        ModuleStatus.FAILED -> stringResource(R.string.home_status_failed)
        ModuleStatus.UNKNOWN -> stringResource(R.string.processing)
    }
    Card(
        modifier = Modifier.fillMaxWidth(),
        colors = CardDefaults.defaultColors(color = containerColor),
        onClick = onClick,
        showIndication = true,
        pressFeedbackType = PressFeedbackType.Tilt,
    ) {
        Box {
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .offset(27.dp, 31.dp),
                contentAlignment = Alignment.BottomEnd,
            ) {
                Icon(
                    modifier = Modifier.size(110.dp),
                    imageVector = when {
                        running -> Icons.Rounded.CheckCircleOutline
                        noRoot -> Icons.Rounded.ErrorOutline
                        else -> Icons.Rounded.Cancel
                    },
                    tint = iconColor,
                    contentDescription = null,
                )
            }
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(16.dp, 14.dp),
                contentAlignment = Alignment.TopStart,
            ) {
                Column {
                    Text(
                        text = title,
                        fontSize = 22.sp,
                        fontWeight = FontWeight.SemiBold,
                        color = textColor,
                    )
                    Spacer(Modifier.height(2.dp))
                    val lines = if (running) {
                        buildList {
                            state.snapshot.activeBackend?.let {
                                add(stringResource(
                                    R.string.status_line_backend,
                                    it,
                                    state.snapshot.activeVersion.orEmpty(),
                                ))
                            }
                            state.snapshot.enforcing?.let {
                                add(stringResource(
                                    R.string.status_line_mode,
                                    stringResource(if (it) R.string.overview_enforcing else R.string.overview_permissive),
                                ))
                            }
                            if (state.snapshot.kmi.isNotBlank()) {
                                add(stringResource(R.string.status_line_kmi, state.snapshot.kmi))
                            }
                            add(stringResource(R.string.status_line_manage))
                        }
                    } else {
                        listOf(state.snapshot.statusDetail)
                    }
                    lines.forEach { line ->
                        Text(
                            text = line,
                            fontSize = 13.sp,
                            color = when {
                                failed -> Color(0xFFB3261E)
                                noRoot -> Color(0xFF8A5A00)
                                else -> textColor.copy(alpha = 0.7f)
                            },
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun buildUserThreadText(snapshot: ModuleSnapshot): String {
    val resident = stringResource(R.string.resident)
    return buildList {
        add("[AFX/Monitor] $resident")
        add("[AFX/ZygKiller] $resident")
        repeat(snapshot.scanThreads) { index ->
            add("[AFX/Scaner:${index + 1}]")
        }
    }.joinToString("\n")
}

@Composable
private fun OverviewCard(state: HomeUiState) {
    val snapshot = state.snapshot
    val timeout = if (snapshot.kernelThreadRunning) {
        if (snapshot.kernelThreadCount > 0) {
            stringResource(R.string.overview_thread_running_count, snapshot.kernelThreadCount)
        } else {
            stringResource(R.string.overview_thread_running)
        }
    } else {
        stringResource(R.string.overview_thread_stopped)
    }
    val mode = when (snapshot.enforcing) {
        true -> stringResource(R.string.overview_enforcing)
        false -> stringResource(R.string.overview_permissive)
        null -> "—"
    }
    Card(modifier = Modifier.fillMaxWidth()) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(16.dp),
        ) {
            Text(
                text = stringResource(R.string.overview_title),
                fontSize = MiuixTheme.textStyles.headline1.fontSize,
                fontWeight = FontWeight.SemiBold,
                color = colorScheme.onSurface,
                modifier = Modifier.padding(bottom = 12.dp),
            )
            InfoRow(
                icon = Icons.Filled.Memory,
                title = stringResource(R.string.overview_kernel_thread),
                content = timeout,
            )
            InfoRow(
                icon = Icons.Filled.Group,
                title = stringResource(R.string.overview_user_threads),
                content = if (snapshot.userThreadsRunning) {
                    buildUserThreadText(snapshot)
                } else {
                    stringResource(R.string.overview_thread_stopped)
                },
            )
            InfoRow(
                icon = Icons.Filled.Security,
                title = stringResource(R.string.overview_mode),
                content = mode,
            )
            InfoRow(
                icon = Icons.Filled.Bolt,
                title = stringResource(R.string.overview_backend),
                content = snapshot.activeBackend ?: "—",
            )
            InfoRow(
                icon = Icons.Filled.Dns,
                title = stringResource(R.string.overview_daemon),
                content = if (snapshot.daemonRunning) {
                    stringResource(R.string.overview_daemon_running)
                } else {
                    stringResource(R.string.overview_daemon_stopped)
                },
                bottomPadding = 0.dp,
            )
        }
    }
}

@Composable
private fun InfoCard(state: HomeUiState) {
    val snapshot = state.snapshot
    Card(modifier = Modifier.fillMaxWidth()) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(16.dp),
        ) {
            val backend = snapshot.activeBackend ?: "NONE"
            if (backend != "KPM") {
                InfoRow(
                    icon = Icons.Filled.Extension,
                    title = stringResource(R.string.home_ko_version),
                    content = snapshot.koVersion,
                )
            }
            if (backend != "KO") {
                InfoRow(
                    icon = Icons.Filled.Extension,
                    title = stringResource(R.string.home_kpm_version),
                    content = snapshot.kpmVersion,
                )
            }
            InfoRow(
                icon = Icons.Filled.Memory,
                title = stringResource(R.string.home_kernel_version),
                content = snapshot.kernelVersion,
            )
            InfoRow(
                icon = Icons.Filled.Smartphone,
                title = stringResource(R.string.home_device_model),
                content = snapshot.deviceModel,
                bottomPadding = 0.dp,
            )
        }
    }
}

@Composable
private fun InfoRow(
    icon: ImageVector,
    title: String,
    content: String,
    bottomPadding: Dp = 20.dp,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(bottom = bottomPadding),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            imageVector = icon,
            contentDescription = null,
            modifier = Modifier
                .padding(end = 12.dp)
                .size(24.dp),
            tint = colorScheme.onSurface,
        )
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = title,
                fontSize = MiuixTheme.textStyles.headline1.fontSize,
                fontWeight = FontWeight.Medium,
                color = colorScheme.onSurface,
            )
            Text(
                text = content,
                fontSize = MiuixTheme.textStyles.body2.fontSize,
                color = colorScheme.onSurfaceVariantSummary,
                modifier = Modifier.padding(top = 2.dp),
            )
        }
    }
}

@Composable
private fun TopBar(
    scrollBehavior: ScrollBehavior,
    backdrop: LayerBackdrop?,
    barColor: Color,
    onRefresh: () -> Unit,
) {
    BlurredBar(backdrop) {
        TopAppBar(
            color = barColor,
            title = stringResource(R.string.app_name),
            scrollBehavior = scrollBehavior,
            actions = {
                IconButton(onClick = onRefresh) {
                    Icon(
                        imageVector = MiuixIcons.Refresh,
                        contentDescription = stringResource(R.string.home_refresh),
                        tint = colorScheme.onSurface,
                    )
                }
            },
        )
    }
}

@Composable
private fun LearnMoreCard(onOpenUrl: (String) -> Unit) {
    val url = stringResource(R.string.home_learn_more_url)
    Card(modifier = Modifier.fillMaxWidth()) {
        ArrowPreference(
            title = stringResource(R.string.home_learn_more_title, stringResource(R.string.app_name)),
            summary = stringResource(R.string.home_learn_more_summary),
            startAction = {
                Icon(
                    imageVector = Icons.AutoMirrored.Filled.MenuBook,
                    modifier = Modifier
                        .padding(end = 6.dp)
                        .size(24.dp),
                    tint = colorScheme.onBackground,
                    contentDescription = null,
                )
            },
            onClick = { onOpenUrl(url) },
        )
    }
}

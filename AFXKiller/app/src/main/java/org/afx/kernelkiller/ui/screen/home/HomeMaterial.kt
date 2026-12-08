package org.afx.kernelkiller.ui.screen.home

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.MenuBook
import androidx.compose.material.icons.filled.Bolt
import androidx.compose.material.icons.filled.Dns
import androidx.compose.material.icons.filled.Extension
import androidx.compose.material.icons.filled.Group
import androidx.compose.material.icons.filled.Memory
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Security
import androidx.compose.material.icons.filled.Smartphone
import androidx.compose.material.icons.rounded.Cancel
import androidx.compose.material.icons.rounded.CheckCircleOutline
import androidx.compose.material.icons.rounded.ErrorOutline
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LargeFlexibleTopAppBar
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.material3.rememberTopAppBarState
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import org.afx.kernelkiller.BuildConfig
import org.afx.kernelkiller.R
import org.afx.kernelkiller.data.ModuleSnapshot
import org.afx.kernelkiller.data.ModuleStatus
import org.afx.kernelkiller.ui.component.material.SegmentedColumn
import org.afx.kernelkiller.ui.component.material.SegmentedListItem
import org.afx.kernelkiller.ui.component.material.TonalCard

@Composable
fun HomePagerMaterial(
    state: HomeUiState,
    actions: HomeActions,
    bottomInnerPadding: Dp,
) {
    val scrollBehavior = TopAppBarDefaults.exitUntilCollapsedScrollBehavior(rememberTopAppBarState())
    val learnMoreUrl = stringResource(R.string.home_learn_more_url)
    Scaffold(
        topBar = {
            LargeFlexibleTopAppBar(
                title = { Text(stringResource(R.string.app_name)) },
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = MaterialTheme.colorScheme.surface,
                    scrolledContainerColor = MaterialTheme.colorScheme.surface,
                ),
                windowInsets = WindowInsets.safeDrawing.only(WindowInsetsSides.Top + WindowInsetsSides.Horizontal),
                scrollBehavior = scrollBehavior,
                actions = {
                    IconButton(onClick = actions.onRefresh) {
                        Icon(
                            imageVector = Icons.Filled.Refresh,
                            contentDescription = stringResource(R.string.home_refresh),
                        )
                    }
                },
            )
        },
        contentWindowInsets = WindowInsets.safeDrawing.only(WindowInsetsSides.Top + WindowInsetsSides.Horizontal),
    ) { paddingValues ->
        LazyColumn(
            modifier = Modifier
                .fillMaxSize()
                .padding(paddingValues)
                .nestedScroll(scrollBehavior.nestedScrollConnection)
                .padding(horizontal = 16.dp),
        ) {
            item {
                Spacer(Modifier.height(12.dp))
                if (BuildConfig.IS_PR_BUILD) {
                    TonalCard(
                        modifier = Modifier.fillMaxWidth(),
                        containerColor = MaterialTheme.colorScheme.tertiaryContainer,
                    ) {
                        Text(
                            text = stringResource(R.string.home_pr_build),
                            color = MaterialTheme.colorScheme.onTertiaryContainer,
                            modifier = Modifier.padding(16.dp),
                        )
                    }
                    Spacer(Modifier.height(12.dp))
                }
                StatusCardMaterial(state.snapshot, actions.onStatusClick)
                if (state.snapshot.status != ModuleStatus.NO_ROOT) {
                    Spacer(Modifier.height(12.dp))
                    OverviewCardMaterial(state.snapshot)
                }
                Spacer(Modifier.height(12.dp))
                InfoCardMaterial(state.snapshot)
                Spacer(Modifier.height(12.dp))
                SegmentedColumn(
                    content = listOf {
                        SegmentedListItem(
                            onClick = { actions.onOpenUrl(learnMoreUrl) },
                            headlineContent = {
                                Text(stringResource(R.string.home_learn_more_title, stringResource(R.string.app_name)))
                            },
                            supportingContent = { Text(stringResource(R.string.home_learn_more_summary)) },
                            leadingContent = {
                                Icon(
                                    imageVector = Icons.AutoMirrored.Filled.MenuBook,
                                    contentDescription = null,
                                    modifier = Modifier.size(24.dp),
                                )
                            },
                        )
                    },
                )
                Spacer(Modifier.height(bottomInnerPadding))
            }
        }
    }
}

@Composable
private fun StatusCardMaterial(snapshot: ModuleSnapshot, onClick: () -> Unit) {
    val status = snapshot.status
    val running = status == ModuleStatus.RUNNING
    val failed = status == ModuleStatus.FAILED
    val noRoot = status == ModuleStatus.NO_ROOT
    val containerColor = when {
        running -> MaterialTheme.colorScheme.secondaryContainer
        failed -> MaterialTheme.colorScheme.errorContainer
        noRoot -> MaterialTheme.colorScheme.tertiaryContainer
        else -> MaterialTheme.colorScheme.surfaceContainerHigh
    }
    val contentColor = androidx.compose.material3.contentColorFor(containerColor)
    val title = when (status) {
        ModuleStatus.RUNNING -> stringResource(R.string.home_status_running)
        ModuleStatus.NO_ROOT -> stringResource(R.string.home_status_no_root)
        ModuleStatus.NOT_INSTALLED -> stringResource(R.string.home_status_not_installed)
        ModuleStatus.FAILED -> stringResource(R.string.home_status_failed)
        ModuleStatus.UNKNOWN -> stringResource(R.string.processing)
    }
    TonalCard(
        modifier = Modifier.fillMaxWidth(),
        containerColor = containerColor,
        onClick = onClick,
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(20.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Icon(
                imageVector = when {
                    running -> Icons.Rounded.CheckCircleOutline
                    noRoot -> Icons.Rounded.ErrorOutline
                    else -> Icons.Rounded.Cancel
                },
                contentDescription = null,
                tint = contentColor,
                modifier = Modifier.size(40.dp),
            )
            Column(modifier = Modifier.padding(start = 16.dp)) {
                Text(
                    text = title,
                    style = MaterialTheme.typography.titleLarge,
                    fontWeight = FontWeight.SemiBold,
                    color = contentColor,
                )
                val lines = if (running) {
                    buildList {
                        snapshot.activeBackend?.let {
                            add(stringResource(
                                R.string.status_line_backend,
                                it,
                                snapshot.activeVersion.orEmpty(),
                            ))
                        }
                        snapshot.enforcing?.let {
                            add(stringResource(
                                R.string.status_line_mode,
                                stringResource(if (it) R.string.overview_enforcing else R.string.overview_permissive),
                            ))
                        }
                        if (snapshot.kmi.isNotBlank()) {
                            add(stringResource(R.string.status_line_kmi, snapshot.kmi))
                        }
                        add(stringResource(R.string.status_line_manage))
                    }
                } else {
                    listOf(snapshot.statusDetail)
                }
                lines.forEach { line ->
                    Text(
                        text = line,
                        style = MaterialTheme.typography.bodyMedium,
                        color = contentColor.copy(alpha = 0.72f),
                    )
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
private fun OverviewCardMaterial(snapshot: ModuleSnapshot) {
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
    SegmentedColumn(
        title = stringResource(R.string.overview_title),
        content = listOf(
            {
                OverviewRowMaterial(
                    icon = Icons.Filled.Memory,
                    title = stringResource(R.string.overview_kernel_thread),
                    content = timeout,
                )
            },
            {
                OverviewRowMaterial(
                    icon = Icons.Filled.Group,
                    title = stringResource(R.string.overview_user_threads),
                    content = if (snapshot.userThreadsRunning) {
                        buildUserThreadText(snapshot)
                    } else {
                        stringResource(R.string.overview_thread_stopped)
                    },
                )
            },
            {
                OverviewRowMaterial(
                    icon = Icons.Filled.Security,
                    title = stringResource(R.string.overview_mode),
                    content = mode,
                )
            },
            {
                OverviewRowMaterial(
                    icon = Icons.Filled.Bolt,
                    title = stringResource(R.string.overview_backend),
                    content = snapshot.activeBackend ?: "—",
                )
            },
            {
                OverviewRowMaterial(
                    icon = Icons.Filled.Dns,
                    title = stringResource(R.string.overview_daemon),
                    content = if (snapshot.daemonRunning) {
                        stringResource(R.string.overview_daemon_running)
                    } else {
                        stringResource(R.string.overview_daemon_stopped)
                    },
                )
            },
        ),
    )
}

@Composable
private fun OverviewRowMaterial(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    title: String,
    content: String,
) {
    SegmentedListItem(
        headlineContent = { Text(title) },
        supportingContent = { Text(content) },
        leadingContent = {
            Icon(
                imageVector = icon,
                contentDescription = null,
                modifier = Modifier.size(24.dp),
            )
        },
    )
}

@Composable
private fun InfoCardMaterial(snapshot: ModuleSnapshot) {
    val backend = snapshot.activeBackend ?: "NONE"
    SegmentedColumn(
        content = buildList {
            if (backend != "KPM") {
                add {
                    InfoRowMaterial(
                        icon = Icons.Filled.Extension,
                        title = stringResource(R.string.home_ko_version),
                        content = snapshot.koVersion,
                    )
                }
            }
            if (backend != "KO") {
                add {
                    InfoRowMaterial(
                        icon = Icons.Filled.Extension,
                        title = stringResource(R.string.home_kpm_version),
                        content = snapshot.kpmVersion,
                    )
                }
            }
            add {
                InfoRowMaterial(
                    icon = Icons.Filled.Memory,
                    title = stringResource(R.string.home_kernel_version),
                    content = snapshot.kernelVersion,
                )
            }
            add {
                InfoRowMaterial(
                    icon = Icons.Filled.Smartphone,
                    title = stringResource(R.string.home_device_model),
                    content = snapshot.deviceModel,
                )
            }
        },
    )
}

@Composable
private fun InfoRowMaterial(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    title: String,
    content: String,
) {
    SegmentedListItem(
        headlineContent = { Text(title) },
        supportingContent = { Text(content) },
        leadingContent = {
            Icon(
                imageVector = icon,
                contentDescription = null,
                modifier = Modifier.size(24.dp),
            )
        },
    )
}

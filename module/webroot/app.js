(function () {
    'use strict';

    const $ = function (id) {
        return document.getElementById(id);
    };

    const hasBridge = typeof window.ksu !== 'undefined' &&
        typeof window.ksu.exec === 'function';

    let callbackCounter = 0;
    let moduleId = 'afx_thread_killer';
    let moduleDir = '/data/adb/modules/afx_thread_killer';
    let configPath = moduleDir + '/config';
    let loadedConfig = null;
    let busy = false;
    let toastTimer = 0;

    function trim(value) {
        return String(value == null ? '' : value).trim();
    }

    function sleep(milliseconds) {
        return new Promise(function (resolve) {
            setTimeout(resolve, milliseconds);
        });
    }

    function shQuote(value) {
        return '\'' + String(value).replace(/'/g, '\'\\\'\'') + '\'';
    }

    function utf8ToBase64(value) {
        const bytes = new TextEncoder().encode(String(value));
        let binary = '';
        const chunkSize = 0x8000;
        for (let offset = 0; offset < bytes.length; offset += chunkSize) {
            binary += String.fromCharCode.apply(
                null,
                bytes.subarray(offset, Math.min(offset + chunkSize, bytes.length))
            );
        }
        return btoa(binary);
    }

    function base64ToUtf8(value) {
        const binary = atob(String(value).replace(/\s+/g, ''));
        const bytes = new Uint8Array(binary.length);
        for (let i = 0; i < binary.length; i += 1) {
            bytes[i] = binary.charCodeAt(i);
        }
        return new TextDecoder().decode(bytes);
    }

    function ksuExec(command) {
        return new Promise(function (resolve, reject) {
            if (!hasBridge) {
                reject(new Error('WebUI 接口不可用'));
                return;
            }
            const callbackName = '__afx_webui_' + Date.now() + '_' + callbackCounter;
            callbackCounter += 1;
            let settled = false;
            let timer = 0;
            function finish(error, result) {
                if (settled) {
                    return;
                }
                settled = true;
                if (timer) {
                    window.clearTimeout(timer);
                }
                delete window[callbackName];
                if (error) {
                    reject(error);
                } else {
                    resolve(result);
                }
            }
            window[callbackName] = function (errno, stdout, stderr) {
                finish(null, {
                    errno: Number(errno),
                    stdout: String(stdout == null ? '' : stdout),
                    stderr: String(stderr == null ? '' : stderr)
                });
            };
            timer = window.setTimeout(function () {
                finish(new Error('命令执行超时'));
            }, 15000);
            try {
                window.ksu.exec(command, JSON.stringify({}), callbackName);
            } catch (error) {
                finish(error);
            }
        });
    }

    function showToast(message, isError) {
        const element = $('toast');
        if (!element) {
            return;
        }
        window.clearTimeout(toastTimer);
        element.textContent = String(message);
        element.classList.toggle('error', Boolean(isError));
        element.classList.add('visible');
        toastTimer = window.setTimeout(function () {
            element.classList.remove('visible');
        }, 2800);
    }

    function setBusy(value) {
        busy = Boolean(value);
        document.querySelectorAll('button').forEach(function (button) {
            button.disabled = busy;
        });
    }

    function setBadge(text, kind) {
        const badge = $('statusBadge');
        badge.textContent = text;
        badge.className = 'badge ' + (kind || 'badge-idle');
    }

    function dirname(path) {
        const index = String(path).lastIndexOf('/');
        if (index <= 0) {
            return '/';
        }
        return String(path).slice(0, index);
    }

    function parsePid(text) {
        const lines = String(text).split(/\r?\n/);
        for (const line of lines) {
            const value = trim(line);
            if (/^\d+$/.test(value)) {
                const pid = Number.parseInt(value, 10);
                if (pid > 1) {
                    return pid;
                }
            }
        }
        return 0;
    }

    async function readTextFile(path) {
        const result = await ksuExec('base64 < ' + shQuote(path) + ' 2>/dev/null');
        if (result.errno !== 0) {
            throw new Error('读取失败: ' + path);
        }
        return base64ToUtf8(result.stdout);
    }

    async function writeTextFile(path, content) {
        const encoded = utf8ToBase64(content);
        const result = await ksuExec(
            'printf \'%s\' ' + shQuote(encoded) + ' | base64 -d > ' + shQuote(path)
        );
        if (result.errno !== 0) {
            throw new Error('写入失败: ' + path);
        }
        await ksuExec('chmod 0644 ' + shQuote(path) + ' 2>/dev/null || true');
    }

    async function isPidAlive(pid) {
        if (!pid) {
            return false;
        }
        const result = await ksuExec('kill -0 ' + String(pid) + ' 2>/dev/null');
        return result.errno === 0;
    }

    async function isOurProcess(pid) {
        if (!pid) {
            return false;
        }
        const command = 'if [ -r /proc/' + String(pid) +
            '/cmdline ]; then tr \'\\0\' \' \' < /proc/' + String(pid) + '/cmdline; fi';
        const result = await ksuExec(command);
        return result.errno === 0 && result.stdout.indexOf('afx_thread_killer') >= 0;
    }

    async function readThreadNames(pid) {
        if (!pid) {
            return [];
        }
        const command = 'for d in /proc/' + String(pid) +
            '/task/*; do if [ -r "$d/comm" ]; then cat "$d/comm"; fi; done 2>/dev/null';
        const result = await ksuExec(command);
        if (result.errno !== 0) {
            return [];
        }
        return result.stdout.split(/\r?\n/).map(trim).filter(Boolean);
    }

    function detectModuleId() {
        let id = 'afx_thread_killer';
        let path = '';
        try {
            if (hasBridge && typeof window.ksu.moduleInfo === 'function') {
                const raw = window.ksu.moduleInfo();
                const text = trim(raw);
                if (text) {
                    try {
                        const info = JSON.parse(text);
                        if (info && (info.id || info.moduleId)) {
                            id = String(info.id || info.moduleId);
                        }
                        if (info && (info.path || info.modulePath || info.dir)) {
                            path = String(info.path || info.modulePath || info.dir);
                        }
                    } catch (error) {
                        if (/^[A-Za-z0-9._-]+$/.test(text)) {
                            id = text;
                        }
                    }
                }
            }
        } catch (error) {
            id = 'afx_thread_killer';
        }
        return { id: id, path: path };
    }

    async function detectConfigPath(id, modulePath) {
        const candidates = [];
        if (modulePath) {
            candidates.push(modulePath.replace(/\/+$/, '') + '/config');
        }
        candidates.push('/data/adb/modules/' + id + '/config');
        candidates.push('/data/adb/modules_update/' + id + '/config');
        const unique = [];
        const seen = new Set();
        candidates.forEach(function (candidate) {
            if (!seen.has(candidate)) {
                seen.add(candidate);
                unique.push(candidate);
            }
        });
        const command = 'for p in ' + unique.map(shQuote).join(' ') +
            '; do if [ -f "$p" ]; then printf \'%s\' "$p"; exit 0; fi; done; exit 1';
        const result = await ksuExec(command);
        if (result.errno === 0 && trim(result.stdout)) {
            return trim(result.stdout);
        }
        return unique[0];
    }

    function fillForm(config) {
        $('zygoteKills').value = AFXConfig.formatEntries(config.zygoteKills);
        $('nativeKills').value = AFXConfig.formatEntries(config.nativeKills);
        $('excludes').value = AFXConfig.formatEntries(config.excludes);
        $('mode').value = config.mode === 'Permissive' ? 'Permissive' : 'Enforcing';
        $('signal').value = config.signal || '-9';
        $('threads').value = String(config.threads || 2);
        $('lowMem').checked = Boolean(config.lowMemMode) && !config.customMode;
        $('customMode').checked = Boolean(config.customMode);
        $('customInterval').value = config.customIntervalMs || '500';
        $('logFile').value = config.logFile || '/sdcard/AFX/AFXThreadKiller.log';
        $('pidFile').value = config.pidFile || '/sdcard/AFX/AFXThreadKiller.pid';
        updateIntervalControls('load');
    }

    function collectForm() {
        const threadValue = Number.parseInt($('threads').value, 10);
        const customMode = $('customMode').checked;
        return {
            zygoteKills: AFXConfig.splitEntries($('zygoteKills').value),
            nativeKills: AFXConfig.splitEntries($('nativeKills').value),
            excludes: AFXConfig.splitEntries($('excludes').value),
            mode: $('mode').value === 'Permissive' ? 'Permissive' : 'Enforcing',
            signal: trim($('signal').value) || '-9',
            lowMemMode: customMode ? false : $('lowMem').checked,
            customMode: customMode,
            customIntervalMs: trim($('customInterval').value) || '500',
            threads: Math.min(64, Math.max(1, Number.isFinite(threadValue) ? threadValue : 2)),
            logFile: trim($('logFile').value) || '/sdcard/AFX/AFXThreadKiller.log',
            pidFile: trim($('pidFile').value) || '/sdcard/AFX/AFXThreadKiller.pid'
        };
    }

    function updateIntervalControls(source) {
        const lowMem = $('lowMem');
        const customMode = $('customMode');
        if (source === 'lowmem' && lowMem.checked) {
            customMode.checked = false;
        }
        if (source === 'custom' && customMode.checked) {
            lowMem.checked = false;
        }
        lowMem.disabled = customMode.checked;
        customMode.disabled = lowMem.checked;
        $('customInterval').disabled = !customMode.checked;
        $('lowMemRow').classList.toggle('control-disabled', customMode.checked);
        $('customRow').classList.toggle('control-disabled', lowMem.checked);
        $('customInterval').closest('.field').classList.toggle('field-disabled', !customMode.checked);
    }

    async function loadConfig(showError) {
        try {
            const content = await readTextFile(configPath);
            loadedConfig = AFXConfig.parseConfig(content);
            fillForm(loadedConfig);
            return true;
        } catch (error) {
            loadedConfig = AFXConfig.parseConfig('');
            fillForm(loadedConfig);
            if (showError) {
                showToast(error.message, true);
            }
            return false;
        }
    }

    async function setStoppedFlag(stopped) {
        const flagPath = moduleDir + '/.webui-stopped';
        await ksuExec(stopped
            ? ': > ' + shQuote(flagPath)
            : 'rm -f ' + shQuote(flagPath));
    }

    async function startService(allowRunning) {
        const pidFile = loadedConfig ? loadedConfig.pidFile : trim($('pidFile').value);
        if (pidFile) {
            try {
                const pid = parsePid(await readTextFile(pidFile));
                if (pid && (await isPidAlive(pid)) && (await isOurProcess(pid))) {
                    if (allowRunning) {
                        return false;
                    }
                    throw new Error('服务已在运行，PID ' + pid);
                }
            } catch (error) {
                if (String(error.message).indexOf('已在运行') >= 0) {
                    throw error;
                }
            }
        }
        const binary = moduleDir + '/afx_thread_killer';
        const command = 'if [ ! -x ' + shQuote(binary) + ' ]; then echo "缺少可执行文件" >&2; exit 127; fi; ' +
            shQuote(binary) + ' --daemon --config ' + shQuote(configPath);
        const result = await ksuExec(command);
        if (result.errno !== 0) {
            throw new Error(trim(result.stderr || result.stdout) || '启动失败');
        }
        await sleep(500);
        return true;
    }

    async function stopService(pidFile) {
        let pid = 0;
        try {
            pid = parsePid(await readTextFile(pidFile));
        } catch (error) {
            return false;
        }
        if (!pid || !(await isPidAlive(pid)) || !(await isOurProcess(pid))) {
            return false;
        }
        await ksuExec('kill -TERM ' + String(pid) + ' 2>/dev/null || true');
        for (let i = 0; i < 20; i += 1) {
            await sleep(100);
            if (!(await isPidAlive(pid))) {
                return true;
            }
        }
        await ksuExec('kill -KILL ' + String(pid) + ' 2>/dev/null || true');
        await sleep(120);
        return !(await isPidAlive(pid));
    }

    async function refreshStatus() {
        const pidFile = loadedConfig ? loadedConfig.pidFile : trim($('pidFile').value);
        const mode = loadedConfig ? loadedConfig.mode : 'Enforcing';
        $('modeValue').textContent = mode === 'Permissive' ? '宽容 Permissive' : '强制 Enforcing';
        try {
            const device = await ksuExec('[ -c /dev/afx-killer ]');
            $('kernelValue').textContent = device.errno === 0 ? '已加载' : '未加载';
            $('kernelValue').classList.toggle('value-bad', device.errno !== 0);
        } catch (error) {
            $('kernelValue').textContent = '未知';
        }
        if (!pidFile) {
            setBadge('未配置', 'badge-idle');
            return;
        }
        try {
            const pid = parsePid(await readTextFile(pidFile));
            if (!pid || !(await isPidAlive(pid)) || !(await isOurProcess(pid))) {
                setBadge('已停止', 'badge-stopped');
                $('pidValue').textContent = '--';
                renderThreads([]);
                return;
            }
            setBadge('运行中', 'badge-running');
            $('pidValue').textContent = String(pid);
            renderThreads(await readThreadNames(pid));
        } catch (error) {
            setBadge('未启动', 'badge-stopped');
            $('pidValue').textContent = '--';
            renderThreads([]);
        }
    }

    function renderThreads(names) {
        const container = $('threadList');
        container.textContent = '';
        if (!names || names.length === 0) {
            const empty = document.createElement('span');
            empty.className = 'chip chip-muted';
            empty.textContent = '暂无数据';
            container.appendChild(empty);
            return;
        }
        names.forEach(function (name) {
            const chip = document.createElement('span');
            chip.className = 'chip';
            chip.textContent = name;
            container.appendChild(chip);
        });
    }

    async function refreshLog() {
        const logPath = trim($('logFile').value) || (loadedConfig ? loadedConfig.logFile : '');
        if (!logPath) {
            $('logView').textContent = '未配置 LogFile。';
            return;
        }
        try {
            const exists = await ksuExec('[ -f ' + shQuote(logPath) + ' ]');
            if (exists.errno !== 0) {
                $('logView').textContent = '日志文件不存在：' + logPath;
                return;
            }
            const result = await ksuExec('tail -n 160 ' + shQuote(logPath));
            $('logView').textContent = result.stdout || '(日志为空)';
        } catch (error) {
            $('logView').textContent = error.message;
        }
    }

    async function saveConfig(restart) {
        if (busy) {
            return;
        }
        const next = collectForm();
        if (next.zygoteKills.length === 0 && next.nativeKills.length === 0) {
            if (!window.confirm('ZyPKills 和 NativeKills 都为空，保存后不会杀死任何进程。继续？')) {
                return;
            }
        }
        const oldPidFile = loadedConfig ? loadedConfig.pidFile : next.pidFile;
        setBusy(true);
        try {
            await writeTextFile(configPath, AFXConfig.buildConfig(next));
            loadedConfig = next;
            if (restart) {
                showToast('配置已保存，正在重启...');
                await setStoppedFlag(true);
                await stopService(oldPidFile);
                await startService(false);
                await setStoppedFlag(false);
                showToast('已保存并重启');
            } else {
                showToast('配置已保存，重启服务后生效');
            }
            await refreshStatus();
            await refreshLog();
        } catch (error) {
            showToast(error.message, true);
        } finally {
            setBusy(false);
        }
    }

    async function restartService() {
        if (busy) {
            return;
        }
        const pidFile = loadedConfig ? loadedConfig.pidFile : trim($('pidFile').value);
        setBusy(true);
        try {
            await setStoppedFlag(true);
            await stopService(pidFile);
            await startService(false);
            await setStoppedFlag(false);
            showToast('服务已重启');
            await refreshStatus();
            await refreshLog();
        } catch (error) {
            showToast(error.message, true);
        } finally {
            setBusy(false);
        }
    }

    function disableUi(message) {
        $('bridgeWarning').classList.remove('hidden');
        $('bridgeWarning').textContent = message || '当前页面没有检测到 WebUI 接口。请通过支持 WebUI 的模块管理器打开。';
        document.querySelectorAll('button,input,textarea,select').forEach(function (element) {
            element.disabled = true;
        });
        setBadge('不可用', 'badge-stopped');
    }

    async function init() {
        if (!hasBridge) {
            disableUi();
            return;
        }
        const context = detectModuleId();
        moduleId = context.id;
        configPath = await detectConfigPath(moduleId, context.path);
        moduleDir = dirname(configPath);
        $('moduleIdValue').textContent = moduleId;
        $('configPathValue').textContent = configPath;

        const loaded = await loadConfig(true);
        if (!loaded) {
            showToast('未找到配置文件，保存时会创建: ' + configPath, true);
        }
        await refreshStatus();
        await refreshLog();

        $('refreshStatusBtn').addEventListener('click', refreshStatus);
        $('reloadBtn').addEventListener('click', async function () {
            if (busy) {
                return;
            }
            setBusy(true);
            try {
                const ok = await loadConfig(true);
                if (ok) {
                    showToast('已重新读取配置');
                }
                await refreshStatus();
            } finally {
                setBusy(false);
            }
        });
        $('lowMem').addEventListener('change', function () {
            updateIntervalControls('lowmem');
        });
        $('customMode').addEventListener('change', function () {
            updateIntervalControls('custom');
        });
        $('configForm').addEventListener('submit', function (event) {
            event.preventDefault();
            saveConfig(false);
        });
        $('saveRestartBtn').addEventListener('click', function () {
            saveConfig(true);
        });
        $('startBtn').addEventListener('click', async function () {
            if (busy) {
                return;
            }
            setBusy(true);
            try {
                await setStoppedFlag(false);
                const started = await startService(true);
                showToast(started ? '服务已启动' : '服务已在运行');
                await refreshStatus();
                await refreshLog();
            } catch (error) {
                showToast(error.message, true);
            } finally {
                setBusy(false);
            }
        });
        $('stopBtn').addEventListener('click', async function () {
            if (busy) {
                return;
            }
            const pidFile = loadedConfig ? loadedConfig.pidFile : trim($('pidFile').value);
            setBusy(true);
            try {
                await setStoppedFlag(true);
                const stopped = await stopService(pidFile);
                showToast(stopped ? '服务已停止' : '服务未运行');
                await refreshStatus();
            } catch (error) {
                showToast(error.message, true);
            } finally {
                setBusy(false);
            }
        });
        $('restartBtn').addEventListener('click', restartService);
        $('refreshLogBtn').addEventListener('click', refreshLog);
        $('clearLogBtn').addEventListener('click', async function () {
            if (busy) {
                return;
            }
            const logPath = trim($('logFile').value) || (loadedConfig ? loadedConfig.logFile : '');
            if (!logPath || !window.confirm('清空日志文件？')) {
                return;
            }
            setBusy(true);
            try {
                await ksuExec(': > ' + shQuote(logPath));
                showToast('日志已清空');
                await refreshLog();
            } catch (error) {
                showToast(error.message, true);
            } finally {
                setBusy(false);
            }
        });

        window.setInterval(function () {
            if (!busy) {
                refreshStatus();
            }
        }, 3000);
    }

    document.addEventListener('DOMContentLoaded', init);
}());

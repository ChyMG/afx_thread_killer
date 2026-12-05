(function (global) {
    'use strict';

    function trim(value) {
        return String(value == null ? '' : value).trim();
    }

    function stripInlineComment(line) {
        let inSingle = false;
        let inDouble = false;
        let escaped = false;
        for (let i = 0; i < line.length; i += 1) {
            const ch = line[i];
            if (escaped) {
                escaped = false;
                continue;
            }
            if (ch === '\\' && (inSingle || inDouble)) {
                escaped = true;
                continue;
            }
            if (ch === '"' && !inSingle) {
                inDouble = !inDouble;
                continue;
            }
            if (ch === '\'' && !inDouble) {
                inSingle = !inSingle;
                continue;
            }
            if (ch === '#' && !inSingle && !inDouble) {
                return line.slice(0, i);
            }
        }
        return line;
    }

    function unquote(value) {
        let result = trim(value);
        if (result.length < 2) {
            return result;
        }
        const quote = result[0];
        if ((quote !== '"' && quote !== '\'') || result[result.length - 1] !== quote) {
            return result;
        }
        result = result.slice(1, -1);
        let output = '';
        for (let i = 0; i < result.length; i += 1) {
            const ch = result[i];
            if (ch === '\\' && i + 1 < result.length) {
                const next = result[i + 1];
                if (next === '\\' || next === '"' || next === '\'') {
                    output += next;
                    i += 1;
                    continue;
                }
                if (next === 'n') {
                    output += '\n';
                    i += 1;
                    continue;
                }
                if (next === 't') {
                    output += '\t';
                    i += 1;
                    continue;
                }
            }
            output += ch;
        }
        return output;
    }

    function normalizeKey(key) {
        return String(key).toLowerCase().replace(/[-_\s]/g, '');
    }

    function splitList(value) {
        const result = [];
        const seen = new Set();
        String(value).split(',').forEach(function (item) {
            const cleaned = trim(item);
            if (cleaned && !seen.has(cleaned)) {
                seen.add(cleaned);
                result.push(cleaned);
            }
        });
        return result;
    }

    function splitEntries(value) {
        const result = [];
        const seen = new Set();
        String(value).split(/[\n,]+/).forEach(function (item) {
            const cleaned = trim(item);
            if (cleaned && !seen.has(cleaned)) {
                seen.add(cleaned);
                result.push(cleaned);
            }
        });
        return result;
    }

    function parseBoolean(value, fallback) {
        const cleaned = trim(value).toLowerCase();
        if (cleaned === 'true' || cleaned === '1' || cleaned === 'yes' || cleaned === 'on') {
            return true;
        }
        if (cleaned === 'false' || cleaned === '0' || cleaned === 'no' || cleaned === 'off') {
            return false;
        }
        return fallback;
    }

    function parseConfig(text) {
        const result = {
            zygoteKills: [],
            nativeKills: [],
            excludes: [],
            mode: 'Enforcing',
            signal: '-9',
            lowMemMode: true,
            customMode: false,
            customIntervalMs: '500',
            threads: 2,
            logFile: '/sdcard/AFX/AFXThreadKiller.log',
            pidFile: '/sdcard/AFX/AFXThreadKiller.pid',
            unknown: []
        };

        String(text).replace(/^\uFEFF/, '').split(/\r?\n/).forEach(function (line) {
            const cleaned = trim(stripInlineComment(line));
            if (!cleaned) {
                return;
            }
            const equals = cleaned.indexOf('=');
            if (equals < 0) {
                return;
            }
            const rawKey = trim(cleaned.slice(0, equals));
            const value = unquote(cleaned.slice(equals + 1));
            const key = normalizeKey(rawKey);

            if (key === 'zypkills' || key === 'zygpkills' || key === 'zygotekills') {
                result.zygoteKills = splitList(value);
            } else if (key === 'nativekills') {
                result.nativeKills = splitList(value);
            } else if (key === 'kills') {
                result.zygoteKills = splitList(value);
            } else if (key === 'mode') {
                result.mode = trim(value).toLowerCase() === 'permissive' ? 'Permissive' : 'Enforcing';
            } else if (key === 'signal') {
                result.signal = value || '-9';
            } else if (key === 'lowmemmode') {
                result.lowMemMode = parseBoolean(value, true);
            } else if (key === 'custommode') {
                result.customMode = parseBoolean(value, false);
            } else if (key === 'customintervalms') {
                result.customIntervalMs = /^\d+$/.test(trim(value)) ? trim(value) : '500';
            } else if (key === 'threads') {
                const parsed = Number.parseInt(value, 10);
                if (Number.isFinite(parsed)) {
                    result.threads = Math.min(64, Math.max(1, parsed));
                }
            } else if (key === 'noincludes') {
                result.excludes = splitList(value);
            } else if (key === 'logfile') {
                result.logFile = value || result.logFile;
            } else if (key === 'pidfile') {
                result.pidFile = value || result.pidFile;
            } else if (rawKey) {
                result.unknown.push(rawKey);
            }
        });

        if (result.customMode) {
            result.lowMemMode = false;
        }
        return result;
    }

    function quote(value) {
        return '"' + String(value == null ? '' : value)
            .replace(/\\/g, '\\\\')
            .replace(/"/g, '\\"') + '"';
    }

    function buildConfig(config) {
        const customMode = Boolean(config.customMode);
        const lowMemMode = customMode ? false : Boolean(config.lowMemMode);
        const interval = /^\d+$/.test(trim(config.customIntervalMs))
            ? Math.min(60000, Number.parseInt(trim(config.customIntervalMs), 10))
            : 500;
        const lines = [];
        lines.push('ZyPKills=' + quote(splitEntries(config.zygoteKills || []).join(',')));
        lines.push('NativeKills=' + quote(splitEntries(config.nativeKills || []).join(',')));
        lines.push('Mode=' + quote(trim(config.mode).toLowerCase() === 'permissive' ? 'Permissive' : 'Enforcing'));
        lines.push('Signal=' + quote(trim(config.signal) || '-9'));
        lines.push('LowMemMode=' + quote(lowMemMode ? 'true' : 'false'));
        lines.push('CustomMode=' + quote(customMode ? 'true' : 'false'));
        lines.push('CustomIntervalMs=' + quote(String(interval)));
        lines.push('Threads=' + quote(String(Math.min(64, Math.max(1, Number.parseInt(config.threads, 10) || 2)))));
        lines.push('No-includes=' + quote(splitEntries(config.excludes || []).join(',')));
        lines.push('LogFile=' + quote(trim(config.logFile) || '/sdcard/AFX/AFXThreadKiller.log'));
        lines.push('PidFile=' + quote(trim(config.pidFile) || '/sdcard/AFX/AFXThreadKiller.pid'));
        return lines.join('\n') + '\n';
    }

    function formatEntries(items) {
        return (items || []).join('\n');
    }

    const api = {
        trim: trim,
        stripInlineComment: stripInlineComment,
        unquote: unquote,
        splitList: splitList,
        splitEntries: splitEntries,
        parseConfig: parseConfig,
        buildConfig: buildConfig,
        formatEntries: formatEntries,
        quote: quote
    };

    if (typeof module !== 'undefined' && module.exports) {
        module.exports = api;
    }
    global.AFXConfig = api;
}(typeof window !== 'undefined' ? window : globalThis));

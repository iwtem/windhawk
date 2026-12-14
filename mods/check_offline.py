"""Source-level checks for the offline calendar edition. No third-party packages."""
from pathlib import Path
import json
import re
import unittest
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'src'
CORE = SRC / 'windhawk-core'
APP = SRC / 'windhawk'
FRONT = SRC / 'windhawk-frontend/apps/windhawk-frontend/src'
CALENDAR = ROOT / 'mods/china-holidays-offline.wh.cpp'


def read(path):
    return path.read_text(encoding='utf-8-sig')


class OfflineTests(unittest.TestCase):
    def test_tray_package(self):
        offline = ROOT / 'offline'
        stage = read(offline / 'stage.ps1')
        native = read(offline / 'native.ps1')
        hosts = '|'.join(re.findall(r'^// @include\s+(\S+)', read(CALENDAR), re.M))
        self.assertIn(f"$hosts='{hosts}'", stage)
        self.assertIn('Exclude=*\nInclude=$hosts', stage)
        self.assertIn(r'Data\Engine\settings.ini', stage)
        self.assertIn('ChinaCalendar.exe', stage)
        self.assertIn('calendar-tray.cpp', native)
        self.assertNotRegex(native + stage, r'(?i)windhawk(?:-ui)?\.exe|app\.vcxproj|service\.cpp')
        for name in ('calendar-tray.cpp', 'calendar.h'):
            self.assertNotRegex(read(offline / name),
                                r'(?i)WinHttp|InternetOpen|URLDownload|WSAStartup|ShellExecute|CreateProcess')

    def test_project_files(self):
        for project in ('app.vcxproj', 'app.vcxproj.filters'):
            path = APP / 'app' / project
            tree = ElementTree.parse(path)
            for item in tree.iter():
                if item.tag.split('}')[-1] in ('ClCompile', 'ClInclude'):
                    name = item.get('Include')
                    if name and '$' not in name:
                        self.assertTrue((path.parent / name.replace('\\', '/')).is_file(), name)
        self.assertNotIn('SetTimer(Timer::kUpdateCheck', read(APP / 'app/main_window.cpp'))
        self.assertNotIn('CheckForUpdates();', read(APP / 'app/app.cpp'))

    def test_native_transport(self):
        for folder in ('app', 'engine', 'shared'):
            for f in (APP / folder).rglob('*'):
                if f.suffix not in ('.h', '.cpp') or 'libraries' in f.parts:
                    continue
                self.assertNotRegex(read(f), r'(?i)\b(?:WinHttp(?:Open|Connect|SendRequest|ReadData)|'
                                    r'InternetOpen(?:Url)?[AW]?|URLDownloadToFile[AW]?|WSAStartup)\b'
                                    r'|https?://(?:update\.windhawk|msdl\.microsoft)|winhttp\.dll', str(f))
        mod = read(APP / 'engine/mod.cpp')
        body = mod.split('LoadedMod::GetUrlContent(', 1)[1].split('}', 1)[0]
        self.assertIn('return nullptr;', body)
        self.assertIn('ERROR_NOT_SUPPORTED', body)
        self.assertNotIn('LoadMsdia()', read(APP / 'engine/symbol_enum.cpp'))

    def test_core(self):
        services = CORE / 'core/src/services'
        for name in ('repo.rs', 'update.rs'):
            source = read(services / name)
            self.assertIn('Err(CoreError::invalid_request', source)
            self.assertNotRegex(source, r'https?://|deps\(\)\.http|launch_detached')
        self.assertFalse((services / 'install/download.rs').exists())
        self.assertNotIn('Win32_Networking_WinHttp', read(CORE / 'windows/Cargo.toml'))
        adapter = read(CORE / 'windows/src/http.rs').split('#[cfg(test)]')[0]
        self.assertIn('Err(HttpError::transport', adapter)
        self.assertNotRegex(adapter, r'WinHttp|reqwest|TcpStream|\.url\b')
        settings = read(services / 'app_settings.rs')
        self.assertIn('disable_update_check: true', settings)
        self.assertIn('"WindhawkUpdateTask", false, cancel', settings)
        self.assertIn('always_compile_mods_locally: true', settings)

    def test_webview(self):
        config = json.loads(read(CORE / 'ui/tauri.conf.json'))
        self.assertEqual(config['bundle']['windows']['webviewInstallMode']['type'], 'skip')
        policy = config['app']['security']['csp']
        self.assertNotRegex(policy.replace('http://ipc.localhost', ''), r'https?:|\*|\bwss?:')
        self.assertIn("default-src 'none'", policy)
        self.assertIn("img-src 'self'", policy)
        self.assertIn("form-action 'none'", policy)
        native = read(CORE / 'ui/src/shell.rs')
        self.assertIn('NewWindowResponse::Deny', native)
        self.assertIn('offline_page(url)', native)
        self.assertNotIn('.open_url(', native)
        self.assertNotIn('tauri_plugin_opener::', read(CORE / 'ui/src/lib.rs'))
        legacy = read(SRC / 'windhawk-vscode/src/extension.ts')
        self.assertNotRegex(legacy, r'(?:connect|img)-src [^\n]*https?://')
        self.assertNotIn('googletagmanager', read(FRONT / 'index.html'))
        for path in (FRONT / 'app').rglob('*.ts*'):
            if 'mocking' not in path.parts and path.suffix in ('.ts', '.tsx'):
                self.assertNotRegex(read(path), r'\b(?:fetch|WebSocket|XMLHttpRequest|sendBeacon)\s*\(', str(path))

    def test_calendar_only(self):
        mod_id = re.search(r'^// @id\s+(\S+)', read(CALENDAR), re.M).group(1)
        self.assertEqual(mod_id, 'china-holidays-offline')
        for path in (APP / 'engine/mod.cpp', CORE / 'core/src/services/compiler/orchestrate.rs'):
            self.assertIn('"local@' + mod_id + '"', read(path))
            self.assertIn('"' + mod_id + '"', read(path))
        template = CORE / 'ui/src/editor/template.rs'
        include = re.search(r'include_str!\("([^"]+)"\)', read(template)).group(1)
        self.assertEqual((template.parent / include).resolve(), CALENDAR.resolve())


if __name__ == '__main__':
    unittest.main()

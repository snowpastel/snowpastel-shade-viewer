using System;
using System.Diagnostics;
using System.IO;
using System.Windows.Forms;

internal static class Launcher {
    [STAThread]
    static int Main(string[] args) {
        try {
            string root = AppDomain.CurrentDomain.BaseDirectory;
            string viewer = Path.Combine(root, "Viewer");
            string effects = Path.Combine(root, "ScreenEffects");
            string data = Path.Combine(root, "UserData");
            if (!File.Exists(Path.Combine(effects, "ReShade.ini")))
                throw new FileNotFoundException("Extract the entire ZIP before starting the Viewer.");
            Directory.CreateDirectory(data);
#if TRACKING
            const string executable = "SnowPastelShadeTracking.exe";
            const string runtime = "SnowPastelSharedTracking64.dll";
#else
            const string executable = "SnowPastelShadeViewer.exe";
            const string runtime = "SnowPastelExplorerV264.dll";
#endif
            var start = new ProcessStartInfo(Path.Combine(viewer, executable));
            start.UseShellExecute = false;
            start.WorkingDirectory = viewer;
            start.EnvironmentVariables["RESHADE_BASE_PATH_OVERRIDE"] = effects;
            start.EnvironmentVariables["SNOWPASTEL_FULL_RESHADE_DLL"] = Path.Combine(viewer, runtime);
            foreach (string key in new string[] {"RESHADE_DISABLE_GRAPHICS_HOOK", "SNOWPASTEL_REPAIR_SPLIT_IMAGES",
                    "SNOWPASTEL_REPAIR_ACTIVE_ONLY", "SNOWPASTEL_STATE_GUARD", "SNOWPASTEL_STATE_LOCAL_RNG",
                    "SNOWPASTEL_DEPTH_NATIVE_PRESETS"}) start.EnvironmentVariables[key] = "1";
            start.EnvironmentVariables.Remove("RESHADE_DISABLE_INPUT_HOOK");
            start.EnvironmentVariables.Remove("SNOWPASTEL_DEPTH_FIXED_TIME");
            foreach (string key in new string[] {"APPDATA", "LOCALAPPDATA", "TEMP", "TMP"}) {
                string dir = Path.Combine(data, key == "TMP" ? "TEMP" : key);
                Directory.CreateDirectory(dir);
                start.EnvironmentVariables[key] = dir;
            }
            start.Arguments = "--settings settings_snowpastel.xml --set SnowPastelShadeEnabled false --set SnowPastelFXEnabled false --set RenderDepthOfField false";
            if (Array.IndexOf(args, "--multiple") >= 0) start.Arguments += " --multiple";
            Process.Start(start);
            return 0;
        } catch (Exception ex) {
            MessageBox.Show(ex.Message, "SnowPastel Shade Viewer", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
}

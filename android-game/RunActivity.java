package local.nfs.run;
import java.io.*;
import android.graphics.*;
import android.view.*;
import android.os.Bundle;
import org.libsdl.app.SDLActivity;

public final class RunActivity extends SDLActivity {
    private static native void touchPad(int buttons,int x,int y,int brake,int gas);
    private Pad pad;

    private static native long rendererStats();
    private static native void thermalScene(int status, long nowMs);
    private boolean adaptiveScene() {
        return getIntent().getBooleanExtra("thermalScene", "CPH2911".equals(android.os.Build.MODEL)
                && "OP6659L1".equals(android.os.Build.DEVICE));
    }

    // Poll a pair of renderer counters. Never copy a frame or read a log for this overlay.
    private final class RenderHud extends View implements Runnable {
        private final Paint ink = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final android.os.PowerManager thermal = adaptiveScene()
                ? getSystemService(android.os.PowerManager.class) : null;
        private final float unit;
        private long sampleTime, shaderUntil;
        private int lastFrames, lastShaders, fps = -1;
        private boolean loading;
        private String rate = "–";

        RenderHud() {
            super(RunActivity.this);
            android.util.DisplayMetrics metrics = getResources().getDisplayMetrics();
            unit = Math.min(metrics.widthPixels, metrics.heightPixels) / 360f;
            ink.setTextAlign(Paint.Align.CENTER);
            ink.setTypeface(Typeface.DEFAULT_BOLD);
            setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        }

        @Override protected void onWindowVisibilityChanged(int visibility) {
            super.onWindowVisibilityChanged(visibility);
            removeCallbacks(this);
            if (visibility == VISIBLE) {
                sampleTime = shaderUntil = 0;
                fps = -1;
                rate = "–";
                loading = false;
                post(this);
                invalidate();
            }
        }

        @Override protected void onDetachedFromWindow() {
            removeCallbacks(this);
            super.onDetachedFromWindow();
        }

        @Override public void run() {
            if (!isAttachedToWindow() || getWindowVisibility() != VISIBLE) return;
            long now = android.os.SystemClock.uptimeMillis();
            long stats = rendererStats();
            int frames = (int)stats, shaders = (int)(stats >>> 32);
            boolean redraw = false;
            if (sampleTime == 0 || now - sampleTime >= 1000) {
                if (sampleTime != 0) {
                    int next = Math.round((frames - lastFrames) * 1000f / (now - sampleTime));
                    if (next != fps) {
                        fps = next;
                        rate = Integer.toString(fps);
                        redraw = true;
                    }
                }
                if (thermal != null) {
                    // Include time asleep so the controller can detect missing samples.
                    thermalScene(thermal.getCurrentThermalStatus(), android.os.SystemClock.elapsedRealtime());
                }
                sampleTime = now;
                lastFrames = frames;
            }
            if ((shaders & 0xffff) != 0 || shaders != lastShaders) shaderUntil = now + 900;
            lastShaders = shaders;
            boolean busy = now < shaderUntil;
            if (loading != busy) {
                loading = busy;
                redraw = true;
            }
            if (redraw) invalidate();
            postDelayed(this, 200);
        }

        @Override protected void onDraw(Canvas canvas) {
            canvas.scale(unit, unit);
            ink.setColor(0xd911161d);
            canvas.drawRoundRect(0, 0, 56, loading ? 51 : 23, 6, 6, ink);
            ink.setColor(Color.WHITE);
            ink.setTextSize(14);
            canvas.drawText(rate, 17, 16, ink);
            ink.setColor(0xffffb053);
            ink.setTextSize(9);
            canvas.drawText("FPS", 42, 15, ink);
            if (loading) {
                ink.setColor(0x40ffffff);
                canvas.drawRect(6, 22, 50, 22.5f, ink);
                ink.setColor(0xffffb053);
                canvas.drawText("Loading", 28, 34, ink);
                canvas.drawText("shaders…", 28, 45, ink);
            }
        }
    }



    // Inspect only the SDL game surface. No system or touch overlay pixels are read.
    static final class Prompt {
        static final int BOTH=65536|131072, BLUE=16384, RED=8192, GREEN=4096, GOLD=32768;
        static int detect(int[] pixels) {
            int blue=0,red=0,green=0,gold=0,left=0,right=0,gap=0;
            for(int y=7;y<21;y++) for(int x=13;x<56;x++) {
                int rgb=pixels[y*56+x], r=(rgb>>16)&255,g=(rgb>>8)&255,b=rgb&255;
                if(Math.min(r,Math.min(g,b))>180) {
                    if(x>=26 && x<36) left++;
                    if(x>=45 && x<55) right++;
                    if(x>=37 && x<44) gap++;
                }
                if(x<29 || x>41 || y<9 || y>19) continue;
                if(b>75 && b>r+35 && b>g+18) blue++;
                if(r>85 && r>g+48 && r>b+45 && Math.abs(g-b)<30) red++;
                if(g>80 && g>r+22 && g>b+22) green++;
                if(r>120 && g>95 && r>b+65 && g>b+45) gold++;
            }
            if(left>42 && right>42 && gap<22) return BOTH;
            if(blue>32) return BLUE;
            if(red>32 && isolatedIcon(pixels,RED)) return RED;
            if(green>32) return GREEN;
            if(gold>32) return GOLD;
            return 0;
        }
        static final int TITLE=-1, MENU=-2, DRIVE=-3, DRIVE_CONFIRMED=-4;

        // The retry dialog uses a dim, centered heading instead of an orange
        // corner title. Either of its two rows may have the amber selection.
        static boolean retryMenu(int[] frame) {
            int amber=0;
            for(int y=148;y<=164;y++) {
                if(y>154 && y<158) continue;
                for(int x=182;x<246;x++) {
                    int c=frame[y*410+x],r=c>>16&255,g=c>>8&255,b=c&255;
                    if(r>115 && g>42 && r>g+28 && g>b+17) amber++;
                }
            }
            if(amber<14 || amber>230) return false;
            // Look for both ends of the large title and its upper and lower edges.
            for(int side=0;side<2;side++) {
                int left=side==0?70:267;
                int ink=0, outside=0;
                for(int y=80;y<=134;y+=6) for(int x=left;x<left+66;x+=2) {
                    int c=frame[y*410+x],r=c>>16&255,g=c>>8&255,b=c&255;
                    int low=Math.min(r,Math.min(g,b));
                    if(low<65 || Math.max(r,Math.max(g,b))-low>24) continue;
                    if(y<87 || y>126) outside++;
                    else ink++;
                }
                if(ink<42 || ink>174 || outside>44) return false;
            }
            return true;
        }

        static int orangePixels(int[] frame,int left,int top,int width,int height) {
            int count=0;
            for(int y=top;y<top+height;y++) for(int x=left;x<left+width;x++) {
                int rgb=frame[y*410+x],r=rgb>>16&255,g=rgb>>8&255,b=rgb&255;
                if(r>175 && g>35 && g<180 && b<65) count++;
            }
            return count;
        }

        static int screen(int[] frame,int[] patch) {
            // Fixed 410 x 230 game sample. Read just the HUD and prompt regions.
            boolean dialog=false;
            if(orangePixels(frame,118,89,10,9)>=5) {
                int dialogText=0;
                for(int y=67;y<=82;y++) for(int x=114;x<=291;x++) {
                    int c=frame[y*410+x];
                    if((c>>16&255)>110 && (c>>8&255)>110 && (c&255)>110) dialogText++;
                }
                dialog=dialogText>=45;
            }
            if(orangePixels(frame,166,101,111,44)>1300) {
                int yellow=0;
                for(int y=83;y<100;y++) for(int x=129;x<279;x++) {
                    int c=frame[y*410+x];
                    if((c>>16&255)>185 && (c>>8&255)>150 && (c&255)<75) yellow++;
                }
                if(yellow>240) return TITLE;
            }
            // The speedometer is centred at (346,179) in the game area.
            int speed=0,ticks=0;
            for(int y=158;y<186;y++) for(int x=333;x<374;x++) {
                int rgb=frame[y*410+x],r=rgb>>16&255,g=rgb>>8&255,b=rgb&255;
                if(x<359 && y>=170 && r>120 && g>120 && b>120) speed++;
                if(x>=359 && y<183 && r>125 && r*100>135*g && b<100) ticks++;
            }
            if(speed>=12 && ticks>=8) {
                int rim=0;
                for(int i=0;i<32;i++) {
                    double angle=i*Math.PI/16, dx=Math.cos(angle),dy=Math.sin(angle);
                    int inner=255,outer=255,peak=0;
                    for(int d=18;d<=30;d++) {
                        int c=frame[(179+(int)Math.round(dy*d))*410+346+(int)Math.round(dx*d)];
                        int v=Math.min(c&255,Math.min(c>>8&255,c>>16&255));
                        if(d<=20) inner=Math.min(inner,v);
                        else if(d>=28) outer=Math.min(outer,v);
                        else if(d>=22) peak=Math.max(peak,v);
                    }
                    if(peak>75 && peak>inner+30 && peak>outer+30) rim++;
                }
                // On a clear gauge, replace any stale escape prompt immediately.
                if(rim>=12 && speed>=30 && ticks>=20) return DRIVE_CONFIRMED;
                if(rim>=9) {
                    // The route map's orange destination label sits where the
                    // tachometer would be. Check the position counter too.
                    if(orangePixels(frame,189,19,44,24)>=60 &&
                       orangePixels(frame,304,160,70,15)>=18) return 0;
                    return DRIVE;
                }
            }
            for(int y=0;y<28;y++) System.arraycopy(frame,(168+y)*410+177,patch,y*56,56);
            if(retryMenu(frame)) return MENU;
            // Orange flashes in the escape can look like a menu heading.
            // Only override a menu hit for a small, isolated action icon.
            int action=detect(patch);
            if(dialog || orangePixels(frame,44,17,96,12)>32) {
                if(action==0 || !isolatedIcon(patch,action)) return MENU;
            }
            return action;
        }
        static boolean isolatedIcon(int[] patch,int action) {
            if(action==BOTH) return false;
            int spill=0;
            for(int y=4;y<=24;y++) for(int x=24;x<=44;x++) {
                int d=(x-34)*(x-34)+(y-14)*(y-14);
                if(d<49 || d>100) continue;
                int c=patch[y*56+x],r=c>>16&255,g=c>>8&255,b=c&255;
                if((action==BLUE && b>75 && b>r+35 && b>g+18)
                    || (action==RED && r>85 && r>g+48 && r>b+45 && Math.abs(g-b)<30)
                    || (action==GREEN && g>80 && g>r+22 && g>b+22)
                    || (action==GOLD && r>120 && g>95 && r>b+65 && g>b+45)) spill++;
            }
            return spill<24;
        }
    }
    // SDL otherwise selects FULL_USER for resizable windows and allows portrait.
    @Override public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }
    @Override protected String[] getLibraries() { return new String[]{"SDL3","rexhid","rexgpu-xenos-vulkan","main"}; }
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if(mLayout==null) return;
        // A per-window hint for long sessions. The OS decides how to honor it.
        if(getIntent().getBooleanExtra("sustained", false)) {
            try {
                android.os.PowerManager power=getSystemService(android.os.PowerManager.class);
                if(power!=null && power.isSustainedPerformanceModeSupported()) {
                    getWindow().setSustainedPerformanceMode(true);
                    android.util.Log.i("RunPower","Sustained performance requested");
                } else {
                    android.util.Log.i("RunPower","Sustained performance unavailable");
                }
            } catch(RuntimeException e) {
                android.util.Log.w("RunPower","Sustained performance request failed", e);
            }
        }
        RenderHud hud = new RenderHud();
        android.widget.RelativeLayout.LayoutParams bounds = new android.widget.RelativeLayout.LayoutParams(
                (int)Math.ceil(56 * hud.unit), (int)Math.ceil(51 * hud.unit));
        bounds.leftMargin = bounds.topMargin = Math.round(7 * hud.unit);
        mLayout.addView(hud, bounds);
        pad=new Pad();
        mLayout.addView(pad,new ViewGroup.LayoutParams(-1,-1));
        pad.reset();
    }
    @Override protected void onPause() {
        if(pad!=null) pad.reset();
        super.onPause();
    }
    // A saved test profile also works when launching from the Android icon.
    // Individual extras still win. Saving false restores the stock defaults.
    private boolean roadPreset(boolean testedDevice) {
        if (!testedDevice) return false;
        android.content.SharedPreferences prefs = getPreferences(MODE_PRIVATE);
        if (getIntent().hasExtra("saveRoadPreset")) {
            boolean enabled = getIntent().getBooleanExtra("saveRoadPreset", false);
            prefs.edit().putBoolean("roadPreset", enabled).apply();
        }
        return getIntent().getBooleanExtra("roadPreset", prefs.getBoolean("roadPreset", false));
    }

    @Override protected String[] getArguments() {
        // Only the Find X10 has been measured with this combination.
        // Each option can still be overridden independently at cold start.
        boolean testedDevice="CPH2911".equals(android.os.Build.MODEL)
                && "OP6659L1".equals(android.os.Build.DEVICE);
        boolean road = roadPreset(testedDevice);
        boolean road60 = road && getIntent().getIntExtra("frameLimit", 60) == 60 &&
                getIntent().getIntExtra("vblankRate", 120) == 120 &&
                getIntent().getBooleanExtra("pacing60", true);
        try {
            String home=getFilesDir().getAbsolutePath();
            for(String key:new String[]{"HOME","XDG_DATA_HOME","XDG_CONFIG_HOME"})
                android.system.Os.setenv(key,home,true);
            android.system.Os.setenv("XDG_CACHE_HOME",getCacheDir().getAbsolutePath(),true);
            android.system.Os.setenv("NFS_PROFILE_CPU",
                    getIntent().getBooleanExtra("profileCpu", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_LEVEL_PRELOAD",
                    getIntent().getBooleanExtra("levelPreload", true) ? "1" : "0", true);
            android.system.Os.setenv("NFS_LEVEL_DRIVER_CACHE",
                    testedDevice && getIntent().getBooleanExtra("levelDriverCache", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_VECTOR_COMPARE",
                    testedDevice && getIntent().getBooleanExtra("vectorCompare", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_COPY_BLOCKS",
                    testedDevice && getIntent().getBooleanExtra("copyBlocks", true) ? "1" : "0", true);
            android.system.Os.setenv("NFS_SCALAR_COPY",
                    testedDevice && getIntent().getBooleanExtra("scalarCopy", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_FRAME_PACING_60",
                    testedDevice && getIntent().getIntExtra("frameLimit", 60) == 60
                    && getIntent().getBooleanExtra("pacing60", true) ? "1" : "0", true);
            android.system.Os.setenv("NFS_FRAME_DT",
                    testedDevice && getIntent().getBooleanExtra("variableDt", road60) ? "1" : "0", true);
            android.system.Os.setenv("NFS_FRAME_IDLE",
                    testedDevice && getIntent().getBooleanExtra("frameIdle", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_DEFER_REFRESH_FENCE",
                    testedDevice && getIntent().getBooleanExtra("deferRefreshFence", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_SKIP_IDLE_OVERLAY",
                    testedDevice && getIntent().getBooleanExtra("skipIdleOverlay", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_BATCH_EXPORTS",
                    testedDevice && getIntent().getBooleanExtra("batchExports", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_BATCH_TERRAIN",
                    testedDevice && getIntent().getBooleanExtra("batchTerrain", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_PROBE_HALF_RES_PASS",
                    testedDevice && getIntent().getBooleanExtra("probeHalfRes", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_FUSED_SHADOWS",
                    testedDevice && getIntent().getBooleanExtra("fusedShadows", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_FUSED_COLOR",
                    testedDevice && getIntent().getBooleanExtra("fusedColor", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_FUSED_HALVES",
                    testedDevice && getIntent().getBooleanExtra("fusedHalves", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_PAIRED_HALVES",
                    testedDevice && getIntent().getBooleanExtra("pairedHalves", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_PAIRED_DEPTH",
                    testedDevice && getIntent().getBooleanExtra("pairedDepth", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_FUSED_POST",
                    testedDevice && getIntent().getBooleanExtra("fusedPost", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_FUSED_HDR",
                    testedDevice && getIntent().getBooleanExtra("fusedHdr", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_DIRECT_RELOAD",
                    testedDevice && getIntent().getBooleanExtra("directReload", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_MIX_BLOCKS",
                    testedDevice && getIntent().getBooleanExtra("mixBlocks", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_STEREO_RAMP",
                    testedDevice && getIntent().getBooleanExtra("stereoRamp", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_JOB_SEARCH",
                    testedDevice && getIntent().getBooleanExtra("jobSearch", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_PACE_EMPTY_JOBS",
                    testedDevice && getIntent().getBooleanExtra("paceEmptyJobs", true) ? "1" : "0", true);
            android.system.Os.setenv("NFS_PACE_COUNTER_WAIT",
                    testedDevice && getIntent().getBooleanExtra("paceCounterWait", true) ? "1" : "0", true);
            android.system.Os.setenv("NFS_PACE_WORKER_BARRIER",
                    testedDevice && getIntent().getBooleanExtra("paceWorkerBarrier", true) ? "1" : "0", true);
            android.system.Os.setenv("NFS_MIXED_SAMPLES",
                    testedDevice && getIntent().getBooleanExtra("mixedSamples", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_SINGLE_MIP",
                    testedDevice && getIntent().getBooleanExtra("singleMip", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_FIXED_SIGNS",
                    testedDevice && getIntent().getBooleanExtra("fixedSigns", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_PIXEL_MATH",
                    testedDevice && getIntent().getBooleanExtra("pixelMath", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_EMPTY_STENCIL",
                    testedDevice && getIntent().getBooleanExtra("emptyStencil", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_ATLAS_TILES",
                    testedDevice && getIntent().getBooleanExtra("atlasTiles", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_TERRAIN_TEXTURES",
                    testedDevice && getIntent().getBooleanExtra("terrainTextures", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_SKIP_GPU_TIMERS",
                    testedDevice && getIntent().getBooleanExtra("skipGpuTimers", true) ? "1" : "0", true);
            android.system.Os.setenv("NFS_REUSE_INDEX_BINDINGS",
                    getIntent().getBooleanExtra("reuseIndexBindings", road) ? "1" : "0", true);
            android.system.Os.setenv("NFS_ENGINE_DIRECT_MOVES",
                    testedDevice && getIntent().getBooleanExtra("directMoves", false) ? "1" : "0", true);
            android.system.Os.setenv("NFS_HIDE_SCATTERED_MESHES",
                    getIntent().getBooleanExtra("hideScatteredMeshes", false) ? "1" : "0", true);
            boolean smallShadows = getIntent().getBooleanExtra("smallShadows", false);
            boolean smallWorld = getIntent().getBooleanExtra("smallWorld", testedDevice);
            android.system.Os.setenv("NFS_ENGINE_LINEAR_LIGHTS",
                    getIntent().getBooleanExtra("linearLights", testedDevice) ? "1" : "0", true);
            android.system.Os.setenv("NFS_ENGINE_STATIC_ENV",
                    getIntent().getBooleanExtra("staticEnv", testedDevice) ? "1" : "0", true);
            android.system.Os.setenv("NFS_ENGINE_SHADOW_SIZE", smallShadows ? "512" : "", true);
            android.system.Os.setenv("NFS_THERMAL_SCENE", adaptiveScene() ? "1" : "0", true);
            android.system.Os.setenv("NFS_ENGINE_SMALL_WORLD", smallWorld ? "1" : "0", true);
            if (smallShadows || smallWorld || getIntent().getBooleanExtra("engineTrace", false))
                android.system.Os.setenv("NFS_ENGINE_TRACE", "1", true);
            else android.system.Os.unsetenv("NFS_ENGINE_TRACE");
        } catch(android.system.ErrnoException e) { throw new IllegalStateException(e); }
        File root=getExternalFilesDir(null);
        if(root==null) root=getFilesDir();
        File logs = new File(root, "logs");
        if (logs.isDirectory() || logs.mkdirs()) {
            try {
                android.system.Os.setenv("NFS_ANDROID_TRACE", new File(logs, "trace.txt").getAbsolutePath(), true);
            } catch (android.system.ErrnoException e) {
                android.util.Log.w("RunFiles", "Could not enable native traces", e);
            }
        }
        File game=new File(root,"game");
        game.mkdirs();
        try(BufferedReader reader=new BufferedReader(new InputStreamReader(getAssets().open("game-folders.txt")))) {
            String folder;
            while((folder=reader.readLine())!=null) new File(game,folder).mkdirs();
        } catch(IOException e) { throw new IllegalStateException(e); }
        return new String[]{"--app.cache_root="+prepareShaderCache().getAbsolutePath(),
            "--app.log_root="+new File(root,"logs").getAbsolutePath(),
            "--title.game_root="+game.getAbsolutePath(),"--title.entry=Default.xex",
            "--gpu.xenos.occlusion_query_enable=false", "--apu.force_stereo=true", "--apu.max_queued_frames=16", "--gpu.driver=vulkan", "--gpu.xenos.depth_float24_convert_in_pixel_shader=false","--gpu.vulkan.require_fill_mode_non_solid=false",
            "--gpu.vulkan.readback_memexport=true","--gpu.xenos.readback_memexport_fast="+getIntent().getBooleanExtra("fastExports",false),
            "--gpu.xenos.readback_resolve="+(getIntent().getBooleanExtra("lightingReadback",true)?"fast":"none"),
            "--gpu.vulkan.resolve_readback_limit=65536","--gpu.vulkan.resolve_readback_deferred=true",
            "--gpu.vulkan.sync_terrain_masks="+getIntent().getBooleanExtra("syncTerrainMasks",testedDevice),
            "--gpu.vulkan.queue_terrain_masks="+getIntent().getBooleanExtra("queueTerrainMasks",testedDevice),
            "--gpu.xenos.async_shader_compilation=false",
            "--gpu.vulkan.batch_geometry="+getIntent().getBooleanExtra("batchGeometry",testedDevice),
            // Cold-start comparison switches for the classic render pass path.
            "--gpu.vulkan.bounded_classic_draws="+getIntent().getBooleanExtra("boundedPasses",true),
            "--gpu.vulkan.queue_pixel_exports="+getIntent().getBooleanExtra("queueExports",testedDevice),
            "--gpu.vulkan.direct_depth_clears="+getIntent().getBooleanExtra("directClears",testedDevice),
            "--gpu.vulkan.queue_delta_exports="+getIntent().getBooleanExtra("queueDeltas",testedDevice),
            "--gpu.vulkan.tile_load_clears="+getIntent().getBooleanExtra("tileClears",false),
            "--gpu.vulkan.specialize_plain_samples="+(testedDevice && getIntent().getBooleanExtra("plainSamples",road)),
            "--gpu.vulkan.specialize_linear_outputs="+(testedDevice && getIntent().getBooleanExtra("linearOutputs",road)),
            "--gpu.vulkan.specialize_alpha_to_mask="+getIntent().getBooleanExtra("specializeAlpha",road),
            "--gpu.vulkan.queue_transfer_exports="+getIntent().getBooleanExtra("queueTransfers",testedDevice),
            "--gpu.vulkan.reuse_texture_sets="+getIntent().getBooleanExtra("reuseTextureSets",road),
            "--gpu.vulkan.dynamic_constants="+getIntent().getBooleanExtra("dynamicConstants",road),
            "--gpu.frame_limit="+getIntent().getIntExtra("frameLimit",testedDevice?60:0),
            "--gpu.vblank_rate="+getIntent().getIntExtra("vblankRate",testedDevice?120:0),
            "--gpu.vulkan.profile_exports="+getIntent().getBooleanExtra("profileExports",false),
            "--gpu.vulkan.profile_render_passes="+getIntent().getBooleanExtra("profilePasses",false),
            "--gpu.vulkan.dynamic_rendering=false","--gpu.vulkan.pipeline_creation_threads=2","--gpu.vulkan.async_skip_incomplete_frames=false",
            "--runtime.ignore_thread_affinities=true","--ui.fullscreen=true"};
    }
    private File prepareShaderCache() {
        File cache = new File(getFilesDir(), "pipeline-cache");
        try {
            // A new APK can omit the seed, or update it without changing versionCode.
            android.system.Os.unsetenv("NFS_SHADER_SEED");
            String[] names = {"4541094A.xsh", "4541094A.fbo.vk.xpso"};
            String[] assets = getAssets().list("shader-seed");
            if (assets == null || !java.util.Arrays.asList(assets).containsAll(java.util.Arrays.asList(names)))
                return cache;

            File storage = new File(getCacheDir(), "shader-seed");
            java.nio.file.Files.createDirectories(storage.toPath());
            File marker = new File(storage, "apk-update");
            long update = getPackageManager().getPackageInfo(getPackageName(),
                android.content.pm.PackageManager.PackageInfoFlags.of(0)).lastUpdateTime;
            byte[] stamp = Long.toString(update).getBytes(java.nio.charset.StandardCharsets.US_ASCII);
            boolean ready = marker.isFile() &&
                java.util.Arrays.equals(stamp, java.nio.file.Files.readAllBytes(marker.toPath()));
            for (String name : names) ready &= new File(storage, name).length() > 0;
            if (!ready) {
                for (String name : names) {
                    File temporary = File.createTempFile("shader-", ".tmp", storage);
                    try (InputStream source = getAssets().open("shader-seed/" + name)) {
                        java.nio.file.Files.copy(source, temporary.toPath(),
                            java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                        java.nio.file.Files.move(temporary.toPath(), new File(storage, name).toPath(),
                            java.nio.file.StandardCopyOption.ATOMIC_MOVE,
                            java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                    } finally {
                        java.nio.file.Files.deleteIfExists(temporary.toPath());
                    }
                }
                java.nio.file.Files.write(marker.toPath(), stamp);
            }
            android.system.Os.setenv("NFS_SHADER_SEED", storage.getAbsolutePath(), true);
        } catch (IOException | android.system.ErrnoException |
                 android.content.pm.PackageManager.NameNotFoundException e) {
            android.util.Log.w("RunFiles", "Could not prepare optional shader seed", e);
        }
        return cache;
    }

    private final class Pad extends View {
        final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
        final String[] labels={"BACK","START","LB","RB","Y","X","B","A","BRAKE","GAS","▲","▼","◀","▶","LT + RT"};
        final int[] bits={32,16,256,512,32768,16384,8192,4096,65536,131072,1,2,4,8,65536|131072};
        final float[] px={.445f,.555f,.09f,.91f,.89f,.825f,.955f,.89f,.79f,.925f,.28f,.28f,.226f,.334f,.64f};
        final float[] py={.09f,.09f,.36f,.25f,.40f,.53f,.53f,.66f,.855f,.855f,.565f,.80f,.683f,.683f,.855f};
        final RectF[] box=new RectF[bits.length];
        int mask,stick=-1;
        float cx,cy,r,dx,dy;
        static final int MENU=0, SCENE=1, DRIVE=2, PAD=3;
        int mode=SCENE, prompt, gesture, generation, lastSample, repeats;
        float startX,startY;
        boolean selecting, copying, cinematic;
        long responseTime;
        final int[] pixels=new int[410*230], patch=new int[56*28];
        final Bitmap sample=Bitmap.createBitmap(410,230,Bitmap.Config.ARGB_8888);
        final Runnable scan=this::scanPrompt;
        final Runnable release=()->send(0);
        final Runnable repeatAction=new Runnable() {
            @Override public void run() {
                if(mode!=SCENE || gesture!=prompt || gesture<=0 || gesture==Prompt.BOTH) return;
                send(mask==0?gesture:0);
                // Keep a press visible for at least one 12 FPS frame. Only
                // repeat gestures finish faster. Pedal holds stay continuous.
                postDelayed(this,84);
            }
        };
        void scanPrompt() {
            if(mode==PAD || !hasWindowFocus() || !isAttachedToWindow()) return;
            postDelayed(scan,mode==DRIVE?650:mode==MENU?350:180);
            // While a pedal or the stick is held, updateScreen keeps DRIVE locked.
            // Avoid requesting a GPU readback whose result we would discard.
            if(copying || mSurface==null || (mode==DRIVE && (stick>=0 || mask!=0))) return;
            Rect frame=mSurface.getHolder().getSurfaceFrame();
            int h=Math.min(frame.height(),Math.round(frame.width()*9f/16));
            if(h<100) return;
            int w=Math.min(frame.width(),Math.round(h*16f/9));
            int x=(frame.width()-w)/2,y=(frame.height()-h)/2;
            int epoch=generation;
            copying=true;
            try {
                PixelCopy.request(mSurface,new Rect(x,y,x+w,y+h),sample,result->{
                    copying=false;
                    if(epoch!=generation || mode==PAD || result!=PixelCopy.SUCCESS) return;
                    sample.getPixels(pixels,0,410,0,0,410,230);
                    updateScreen(Prompt.screen(pixels,patch));
                },getHandler());
            } catch(IllegalArgumentException ex) { copying=false; }
        }
        void updateScreen(int value) {
            boolean confirmedDrive=value==Prompt.DRIVE_CONFIRMED;
            if(confirmedDrive) value=Prompt.DRIVE;
            if(value==lastSample) repeats++; else { lastSample=value; repeats=1; }
            // A flash must not cancel a held action. A new button or the
            // speedometer still replaces the prompt immediately.
            if(cinematic && value==Prompt.MENU && repeats<4) return;
            if(value==Prompt.MENU && repeats>=2) cinematic=false;
            if(value==Prompt.MENU && (cinematic || repeats<2)) value=0;
            if(value==Prompt.DRIVE && !confirmedDrive && repeats<2) return;
            if(mode==DRIVE && value!=Prompt.DRIVE) {
                if(stick>=0 || mask!=0 || repeats<3) return;
            }
            if(value==0 && prompt>0 && repeats<(gesture==prompt ? 3 : 2)) return;
            if(value>0) cinematic=true;
            if(value==Prompt.DRIVE || value==Prompt.TITLE) cinematic=false;
            int next=value==Prompt.DRIVE?DRIVE:value==Prompt.MENU?MENU:SCENE;
            if(mode==next && prompt==value) return;
            reset(); mode=next; layoutPedals(); prompt=value; responseTime=0;
            invalidate();
        }
        void send(int value) {
            mask=value;
            touchPad(value&65535,0,0,(value&65536)!=0?255:0,(value&131072)!=0?255:0);
            invalidate();
        }
        boolean visible(int i) {
            return mode==PAD || (mode==DRIVE && (i==1 || i==8 || i==9 || i==7 || i==5));
        }
        boolean gestureEvent(MotionEvent e,int action) {
            float x=e.getX(), y=e.getY();
            if(action==MotionEvent.ACTION_DOWN) {
                removeCallbacks(repeatAction); removeCallbacks(release); send(0);
                startX=x; startY=y; gesture=0;
                if(prompt==Prompt.BOTH) gesture=Prompt.BOTH;
                else if(prompt==Prompt.TITLE) gesture=16;
                else if(prompt>0 && prompt!=Prompt.RED) gesture=prompt;
                if(gesture!=0) { responseTime=android.os.SystemClock.uptimeMillis(); send(gesture); }
            } else if(action==MotionEvent.ACTION_POINTER_DOWN && gesture==0) {
                gesture=cinematic?Prompt.BOTH:8192;
                send(gesture);
            } else if(gesture==0 && (action==MotionEvent.ACTION_MOVE || action==MotionEvent.ACTION_UP)) {
                float u=x-startX,v=y-startY;
                if(prompt==Prompt.RED && v < -getHeight()*.065f) gesture=Prompt.RED;
                else if(prompt<=0 && !cinematic) {
                    if(Math.hypot(u,v)>getHeight()*.065f)
                        gesture=Math.abs(u)>Math.abs(v)?(u<0?4:8):(v<0?1:2);
                    else if(action==MotionEvent.ACTION_UP) gesture=4096;
                }
                if(gesture!=0) { responseTime=android.os.SystemClock.uptimeMillis(); send(gesture); }
            }
            if(action==MotionEvent.ACTION_UP) {
                removeCallbacks(repeatAction);
                if(gesture==Prompt.BOTH) send(0);
                else postDelayed(release,90);
            } else if(mode==SCENE && gesture>0 && gesture==prompt && gesture!=Prompt.BOTH &&
                      !getHandler().hasCallbacks(repeatAction)) {
                postDelayed(repeatAction,168);
            }
            return true;
        }
        Pad() {
            super(RunActivity.this);
            paint.setTextAlign(Paint.Align.CENTER);
            paint.setTypeface(Typeface.DEFAULT_BOLD);
            for(int i=0;i<box.length;i++) box[i]=new RectF();
        }
        @Override protected void onSizeChanged(int w,int h,int ow,int oh) {
            cx=w*.115f; cy=h*.715f; r=h*.155f;
            for(int i=0;i<box.length;i++) {
                boolean pedal=(bits[i]&0x30000)!=0;
                float a=i<2?h*.097f:pedal?Math.min(h*.122f,w*.065f):h*.058f;
                float b=i<2?h*.045f:pedal?h*.079f:h*.058f;
                box[i].set(w*px[i]-a,h*py[i]-b,w*px[i]+a,h*py[i]+b);
            }
            layoutPedals();
            reset();
        }
        void layoutPedals() {
            if(getWidth()==0) return;
            // Keep the gauge unobstructed while driving.
            float x=getWidth()*(mode==DRIVE?.625f:px[8]);
            box[8].offsetTo(x-box[8].width()/2,box[8].top);
        }
        void reset() {
            removeCallbacks(repeatAction); removeCallbacks(release);
            gesture=0; selecting=false;
            mask=0; stick=-1; dx=dy=0;
            touchPad(0,0,0,0,0); invalidate();
        }
        @Override public void onWindowFocusChanged(boolean focused) {
            super.onWindowFocusChanged(focused);
            generation++; prompt=0; removeCallbacks(scan);
            if(!focused) reset();
            else if(mode!=PAD) post(scan);
        }
        @Override public boolean onTouchEvent(MotionEvent e) {
            int action=e.getActionMasked(), index=e.getActionIndex();
            if(action==MotionEvent.ACTION_CANCEL) { reset(); return true; }
            if(action==MotionEvent.ACTION_DOWN) selecting=false;
            // A three-finger tap toggles the complete pad without a permanent HUD.
            if(action==MotionEvent.ACTION_POINTER_DOWN && e.getPointerCount()==3) {
                reset(); selecting=true; generation++; prompt=0; repeats=0;
                mode=mode==PAD?SCENE:PAD; layoutPedals();
                removeCallbacks(scan);
                if(mode!=PAD) post(scan);
                return true;
            }
            if(selecting) return true;
            if(mode==MENU || mode==SCENE) return gestureEvent(e,action);
            if(action==MotionEvent.ACTION_UP) { reset(); return true; }
            int oldMask=mask, oldStick=stick;
            float oldDx=dx, oldDy=dy;
            if(action==MotionEvent.ACTION_POINTER_UP && e.getPointerId(index)==stick) stick=-1;
            if((action==MotionEvent.ACTION_DOWN || action==MotionEvent.ACTION_POINTER_DOWN)
                    && stick<0 && Math.hypot(e.getX(index)-cx,e.getY(index)-cy)<r*1.35f)
                stick=e.getPointerId(index);
            mask=0; dx=dy=0;
            for(int i=0;i<e.getPointerCount();i++) {
                if(action==MotionEvent.ACTION_POINTER_UP && i==index) continue;
                float x=e.getX(i), y=e.getY(i);
                if(e.getPointerId(i)==stick) {
                    float d=Math.max(r*.78f,(float)Math.hypot(x-cx,y-cy));
                    dx=(x-cx)/d; dy=(y-cy)/d;
                } else for(int j=0;j<box.length;j++) if(visible(j) && box[j].contains(x,y)) { mask|=bits[j]; break; }
            }
            touchPad(mask&65535,Math.round(dx*32767),Math.round(-dy*32767),
                    (mask&65536)!=0?255:0,(mask&131072)!=0?255:0);
            // Deliver every analog sample, but leave an unchanged overlay
            // alone while a finger rests on a pedal or the stick.
            if(mask!=oldMask || stick!=oldStick ||
               Math.round(dx*r*.69f)!=Math.round(oldDx*r*.69f) ||
               Math.round(dy*r*.69f)!=Math.round(oldDy*r*.69f)) invalidate();
            return true;
        }
        @Override protected void onDraw(Canvas c) {
            float h=getHeight();
            paint.setStyle(Paint.Style.FILL);
            if(mode==SCENE || mode==MENU) {
                if(prompt==0) return;
                float mid=getWidth()*.5f;
                if(prompt==Prompt.TITLE || prompt==Prompt.MENU) {
                    String label=prompt==Prompt.TITLE?"TAP TO START":"Swipe to browse    ·    Tap to select";
                    paint.setTextSize(h*.034f);
                    float radius=paint.measureText(label)*.5f+h*.045f;
                    float y=prompt==Prompt.TITLE?h*.69f:h*.91f;
                    paint.setColor(0xe510151c);
                    c.drawRoundRect(mid-radius,y-h*.043f,mid+radius,y+h*.043f,h*.043f,h*.043f,paint);
                    paint.setColor(0xffffad47);
                    c.drawText(label,mid,y-(paint.ascent()+paint.descent())/2,paint);
                    return;
                }
                boolean hold=prompt==Prompt.BOTH, swipe=prompt==Prompt.RED;
                long now=android.os.SystemClock.uptimeMillis();
                float pulse=(now%900L)/900f;
                float x=mid+h*(hold?.057f:.028f),y=h*.792f;
                float radius=h*(hold?.093f:.074f);
                boolean pressed=mask==prompt || now-responseTime<140;
                paint.setColor(pressed?0xffe77909:0xff101720);
                c.drawCircle(x,y,radius,paint);
                paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(h*.005f);
                paint.setColor(pressed?0xffffffff:0xffffa036);
                c.drawCircle(x,y,radius,paint);
                paint.setAlpha((int)(170*(1-pulse)));
                c.drawCircle(x,y,radius+h*.034f*pulse,paint);
                paint.setStyle(Paint.Style.FILL); paint.setColor(Color.WHITE);
                paint.setTextSize(h*.034f);
                String label=hold?(pressed?"HOLDING":"HOLD"):swipe?"SWIPE":"TAP";
                c.drawText(label,x,y-(paint.ascent()+paint.descent())/2+(swipe?h*.017f:0),paint);
                if(swipe) c.drawText("↑",x,y-h*(.012f+.024f*pulse),paint);
                if(!hold) {
                    paint.setTextSize(h*.029f);
                    String tip=gesture==prompt && now-responseTime>180?"KEEP HOLDING":"Hold to repeat";
                    paint.setColor(0xe510151c);
                    c.drawRoundRect(x-h*.14f,y+h*.09f,x+h*.14f,y+h*.146f,h*.025f,h*.025f,paint);
                    paint.setColor(Color.WHITE);
                    c.drawText(tip,x,y+h*.118f-(paint.ascent()+paint.descent())/2,paint);
                }
                postInvalidateDelayed(50);
                return;
            } else {
                paint.setColor(0x6608121c); c.drawCircle(cx,cy,r,paint);
                paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(h*.003f);
                paint.setColor(0x99ffffff); c.drawCircle(cx,cy,r,paint);
                paint.setStyle(Paint.Style.FILL);
                paint.setColor(stick<0?0x88ffffff:0xffff971f);
                c.drawCircle(cx+Math.round(dx*r*.69f),cy+Math.round(dy*r*.69f),r*.34f,paint);
            }
            for(int i=0;i<box.length;i++) {
                if(!visible(i)) continue;
                RectF b=box[i];
                float corner=b.height()*(i<2||(bits[i]&0x30000)!=0?.24f:.5f);
                paint.setStyle(Paint.Style.FILL);
                paint.setColor((mask&bits[i])==bits[i]?0xdded7a00:0x7708121c);
                c.drawRoundRect(b,corner,corner,paint);
                paint.setStyle(Paint.Style.STROKE);
                paint.setColor(i==9?0xccff9a27:0x99ffffff);
                c.drawRoundRect(b,corner,corner,paint);
                paint.setStyle(Paint.Style.FILL); paint.setColor(0xeaffffff);
                paint.setTextSize(h*(labels[i].length()>1?.034f:.046f));
                c.drawText(mode==DRIVE && i==1?"Pause":labels[i],b.centerX(),b.centerY()-(paint.ascent()+paint.descent())/2,paint);
            }
        }
    }
}






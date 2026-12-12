package com.aaa.highwayvulkan

import android.content.ContentValues
import android.content.res.AssetManager
import android.graphics.Bitmap
import android.graphics.Color
import android.os.Build
import android.os.Bundle
import android.os.Environment
import android.provider.MediaStore
import android.view.*
import android.widget.*
import androidx.appcompat.app.AppCompatActivity
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import java.nio.ByteBuffer
import java.util.Locale

class MainActivity : AppCompatActivity(), SurfaceHolder.Callback, Choreographer.FrameCallback {

    companion object {
        init { System.loadLibrary("highway_vulkan") }
    }

    private external fun nativeInit(surface: Surface, assetManager: AssetManager): Boolean
    private external fun nativeResize(surface: Surface, w: Int, h: Int)
    private external fun nativeRender()
    private external fun nativeDestroy()
    private external fun nativeOnTouchOrbit(dx: Float, dy: Float)
    private external fun nativeOnTouchPan(dx: Float, dy: Float)
    private external fun nativeOnPinchZoom(factor: Float)
    private external fun nativeSetCameraPreset(presetIdx: Int)
    private external fun nativeApplyQualityTier(tier: Int)
    private external fun nativeSetBakeParams(macroCrack: Float, microCrack: Float, warpStrength: Float, tarAmount: Float, edgeChip: Float, dirtFill: Float, paintWear: Float)
    private external fun nativeSetRoadParams(pomDepth: Float, normalStrength: Float, detailStrength: Float, wetness: Float)
    private external fun nativeSetSunParams(elevDeg: Float, azimDeg: Float, cloudShadow: Float)
    private external fun nativeSetPostParams(enableTAA: Int, enableSSR: Int, enableGTAO: Int, enableBloom: Int, bloomStrength: Float, dofAmount: Float)
    private external fun nativeSetCityParams(density: Float, speedMul: Float, enableLOD: Int, streamRadius: Int)
    private external fun nativeSetDriveMode(enabled: Boolean)
    private external fun nativeSetDriveControls(throttle: Float, brake: Float, steer: Float, handbrake: Boolean)
    private external fun nativeRegenerateCity(seed: Int)
    private external fun nativeSetDebugMode(mode: Int)
    private external fun nativeExportPbrMap(mode: Int): ByteArray
    private external fun nativeGetHudStats(): String

    private lateinit var surfaceView: SurfaceView
    private lateinit var hudStats: TextView
    private var running = false
    private var hudTick = 0

    // Material & Render state
    private var macroCrack = 0.78f
    private var microCrack = 0.70f
    private var warpStrength = 0.42f
    private var tarAmount = 0.45f
    private var edgeChip = 0.75f
    private var dirtFill = 0.52f
    private var paintWear = 0.48f

    private var pomDepth = 0.016f
    private var normalStrength = 2.40f
    private var detailStrength = 0.85f
    private var wetness = 0.38f

    private var sunElev = 18f
    private var sunAzim = 142f
    private var cloudShadow = 0.45f

    private var fxTaa = 1
    private var fxSsr = 0
    private var fxGtao = 0
    private var fxBloom = 1
    private var bloomStrength = 0.45f
    private var dofAmount = 0.0f

    private var trafficDensity = 0.6f
    private var trafficSpeed = 1.0f
    private var streamRadius = 2.0f
    private var enableLOD = 1

    // Touch state
    private var lastX = 0f
    private var lastY = 0f
    private var lastPinchDist = 0f

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        setContentView(R.layout.activity_main)

        surfaceView = findViewById(R.id.vulkanSurface)
        hudStats = findViewById(R.id.hudStats)
        surfaceView.holder.addCallback(this)

        setupTouchControls()
        setupTopBar()
        setupGBufferBar()
        setupSettingsDrawer()
        hideSystemBars()
    }

    private fun hideSystemBars() {
        val controller = WindowInsetsControllerCompat(window, window.decorView)
        controller.hide(WindowInsetsCompat.Type.systemBars())
        controller.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
    }

    private fun setupTouchControls() {
        surfaceView.setOnTouchListener { _, ev ->
            when (ev.actionMasked) {
                MotionEvent.ACTION_DOWN -> {
                    lastX = ev.x; lastY = ev.y
                }
                MotionEvent.ACTION_POINTER_DOWN -> {
                    if (ev.pointerCount == 2) {
                        lastPinchDist = pinchDist(ev)
                        lastX = (ev.getX(0) + ev.getX(1)) * 0.5f
                        lastY = (ev.getY(0) + ev.getY(1)) * 0.5f
                    }
                }
                MotionEvent.ACTION_MOVE -> {
                    if (ev.pointerCount == 1) {
                        nativeOnTouchOrbit(ev.x - lastX, ev.y - lastY)
                        lastX = ev.x; lastY = ev.y
                    } else if (ev.pointerCount >= 2) {
                        val cx = (ev.getX(0) + ev.getX(1)) * 0.5f
                        val cy = (ev.getY(0) + ev.getY(1)) * 0.5f
                        nativeOnTouchPan(cx - lastX, cy - lastY)
                        lastX = cx; lastY = cy
                        val d = pinchDist(ev)
                        if (lastPinchDist > 10f && d > 10f) {
                            nativeOnPinchZoom(lastPinchDist / d)
                        }
                        lastPinchDist = d
                    }
                }
            }
            true
        }
    }

    private fun pinchDist(ev: MotionEvent): Float {
        val dx = ev.getX(0) - ev.getX(1)
        val dy = ev.getY(0) - ev.getY(1)
        return kotlin.math.sqrt(dx * dx + dy * dy)
    }

    private fun setupTopBar() {
        val camBtns = listOf(R.id.camOverview, R.id.camAerial, R.id.camRuts, R.id.camMicro, R.id.camCurb, R.id.camCity)
        camBtns.forEachIndexed { idx, id ->
            findViewById<Button>(id).setOnClickListener {
                nativeSetCameraPreset(idx)
                camBtns.forEachIndexed { j, bid ->
                    val b = findViewById<Button>(bid)
                    b.backgroundTintList = android.content.res.ColorStateList.valueOf(
                        if (j == idx) Color.parseColor("#F59E0B") else Color.TRANSPARENT
                    )
                    b.setTextColor(if (j == idx) Color.parseColor("#090B0F") else Color.parseColor("#E2E8F0"))
                }
            }
        }


        var isDriving = false
        var dThrottle = 0f; var dBrake = 0f; var dSteer = 0f
        fun pushDrive() = nativeSetDriveControls(dThrottle, dBrake, dSteer, false)

        val driveOverlay = findViewById<View>(R.id.driveControlsOverlay)
        val btnDrive = findViewById<Button>(R.id.btnDriveMode)
        btnDrive.setOnClickListener {
            isDriving = !isDriving
            nativeSetDriveMode(isDriving)
            driveOverlay.visibility = if (isDriving) View.VISIBLE else View.GONE
            btnDrive.backgroundTintList = android.content.res.ColorStateList.valueOf(
                if (isDriving) Color.parseColor("#10B981") else Color.TRANSPARENT
            )
            btnDrive.setTextColor(if (isDriving) Color.parseColor("#090B0F") else Color.parseColor("#10B981"))
        }

        fun bindHoldBtn(id: Int, onDown: () -> Unit, onUp: () -> Unit) {
            findViewById<Button>(id).setOnTouchListener { _, ev ->
                when (ev.actionMasked) {
                    MotionEvent.ACTION_DOWN -> { onDown(); pushDrive() }
                    MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> { onUp(); pushDrive() }
                }
                true
            }
        }
        bindHoldBtn(R.id.btnGas, { dThrottle = 1f }, { dThrottle = 0f })
        bindHoldBtn(R.id.btnBrake, { dBrake = 1f }, { dBrake = 0f })
        bindHoldBtn(R.id.btnSteerLeft, { dSteer = 1f }, { dSteer = 0f })
        bindHoldBtn(R.id.btnSteerRight, { dSteer = -1f }, { dSteer = 0f })

        findViewById<Button>(R.id.btnZoomIn).setOnClickListener { nativeOnPinchZoom(0.85f) }
        findViewById<Button>(R.id.btnZoomOut).setOnClickListener { nativeOnPinchZoom(1.16f) }

        val spinner = findViewById<Spinner>(R.id.qualitySpinner)
        val tiers = arrayOf("موبايل 60FPS (Low)", "متوازن (Medium)", "عالي + EnvProbe (High)", "ملحمي 2K (Epic)")
        spinner.adapter = ArrayAdapter(this, android.R.layout.simple_spinner_dropdown_item, tiers)
        spinner.setSelection(2)
        spinner.onItemSelectedListener = object : AdapterView.OnItemSelectedListener {
            override fun onItemSelected(p: AdapterView<*>?, v: View?, pos: Int, id: Long) {
                nativeApplyQualityTier(pos)
            }
            override fun onNothingSelected(p: AdapterView<*>?) {}
        }

        findViewById<Button>(R.id.btnFullscreen).setOnClickListener { hideSystemBars() }
        val panel = findViewById<View>(R.id.controlPanel)
        findViewById<Button>(R.id.btnTogglePanel).setOnClickListener {
            panel.visibility = if (panel.visibility == View.VISIBLE) View.GONE else View.VISIBLE
        }
        findViewById<Button>(R.id.btnClosePanel).setOnClickListener { panel.visibility = View.GONE }
        findViewById<Button>(R.id.btnReset).setOnClickListener {
            macroCrack = 0.78f; microCrack = 0.70f; warpStrength = 0.42f; tarAmount = 0.45f
            edgeChip = 0.75f; dirtFill = 0.52f; paintWear = 0.48f
            pomDepth = 0.016f; normalStrength = 2.40f; detailStrength = 0.85f; wetness = 0.38f
            sunElev = 18f; sunAzim = 142f; cloudShadow = 0.45f
            syncAllToNative()
            Toast.makeText(this, "تمت إعادة ضبط الإعدادات", Toast.LENGTH_SHORT).show()
        }
    }

    private fun setupGBufferBar() {
        val modeBtns = listOf(R.id.modePBR, R.id.modeAlbedo, R.id.modeNormal, R.id.modeHeight, R.id.modeRoughness, R.id.modeMasks)
        modeBtns.forEachIndexed { idx, id ->
            findViewById<Button>(id).setOnClickListener {
                nativeSetDebugMode(idx)
                modeBtns.forEachIndexed { j, bid ->
                    val b = findViewById<Button>(bid)
                    b.backgroundTintList = android.content.res.ColorStateList.valueOf(
                        if (j == idx) Color.parseColor("#F59E0B") else Color.TRANSPARENT
                    )
                    b.setTextColor(if (j == idx) Color.parseColor("#090B0F") else Color.parseColor("#CBD5E1"))
                }
            }
        }
    }

    private fun setupSettingsDrawer() {
        val container = findViewById<LinearLayout>(R.id.settingsContainer)
        fun addSlider(label: String, min: Float, max: Float, init: Float, fmt: String, onChange: (Float) -> Unit) {
            val row = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(0, 8, 0, 8) }
            val top = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
            val lbl = TextView(this).apply { text = label; setTextColor(Color.WHITE); textSize = 11f; layoutParams = LinearLayout.LayoutParams(0, -2, 1f) }
            val valTxt = TextView(this).apply { text = String.format(Locale.US, fmt, init); setTextColor(Color.parseColor("#FCD34D")); textSize = 11f }
            top.addView(lbl); top.addView(valTxt)
            val sb = SeekBar(this).apply {
                this.max = 1000
                progress = ((init - min) / (max - min) * 1000f).toInt()
                setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                    override fun onProgressChanged(s: SeekBar?, p: Int, fromUser: Boolean) {
                        val v = min + (p / 1000f) * (max - min)
                        valTxt.text = String.format(Locale.US, fmt, v)
                        onChange(v)
                    }
                    override fun onStartTrackingTouch(s: SeekBar?) {}
                    override fun onStopTrackingTouch(s: SeekBar?) {}
                })
            }
            row.addView(top); row.addView(sb)
            container.addView(row)
        }

        addSlider("تشققات رئيسية (2-4mm)", 0f, 1.5f, macroCrack, "%.2f") { macroCrack = it; syncBake() }
        addSlider("شقوق شعرية (<1mm)", 0f, 1.5f, microCrack, "%.2f") { microCrack = it; syncBake() }
        addSlider("تشويه الانكسار (Slope Warp)", 0f, 1.0f, warpStrength, "%.2f") { warpStrength = it; syncBake() }
        addSlider("القطران المعالج (Tar)", 0f, 1.0f, tarAmount, "%.2f") { tarAmount = it; syncBake() }
        addSlider("تآكل الحواف (Edge Chip)", 0f, 1.5f, edgeChip, "%.2f") { edgeChip = it; syncBake() }
        addSlider("تجمع الرمل (Height Lerp)", 0f, 1.0f, dirtFill, "%.2f") { dirtFill = it; syncBake() }
        addSlider("تآكل دهان الطريق", 0f, 1.0f, paintWear, "%.2f") { paintWear = it; syncBake() }

        addSlider("عمق POM", 0f, 0.04f, pomDepth, "%.3f") { pomDepth = it; syncRoad() }
        addSlider("حدة العموديات (dH/dx)", 0.5f, 5.0f, normalStrength, "%.2f") { normalStrength = it; syncRoad() }
        addSlider("حبيبات مجهرية 24x", 0f, 1.5f, detailStrength, "%.2f") { detailStrength = it; syncRoad() }
        addSlider("بلل المطر والبرك", 0f, 1.0f, wetness, "%.2f") { wetness = it; syncRoad() }

        addSlider("ارتفاع الشمس", 3f, 80f, sunElev, "%.0f°") { sunElev = it; syncSun() }
        addSlider("اتجاه الشمس", 0f, 360f, sunAzim, "%.0f°") { sunAzim = it; syncSun() }
        addSlider("ظلال السحب", 0f, 1.0f, cloudShadow, "%.2f") { cloudShadow = it; syncSun() }
        addSlider("حدة Bloom وأشعة الشمس", 0f, 1.2f, bloomStrength, "%.2f") { bloomStrength = it; syncPost() }
        addSlider("عمق الميدان (DoF + CA)", 0f, 1.0f, dofAmount, "%.2f") { dofAmount = it; syncPost() }


        fun addCheck(label: String, checked: Boolean, onToggle: (Boolean) -> Unit) {
            val cb = CheckBox(this).apply {
                text = label
                isChecked = checked
                setTextColor(Color.WHITE)
                textSize = 11f
                setOnCheckedChangeListener { _, isChecked -> onToggle(isChecked) }
            }
            container.addView(cb)
        }
        addCheck("TAA + YCoCg", fxTaa == 1) { fxTaa = if (it) 1 else 0; syncPost() }
        addCheck("SSR تتبع عمق", fxSsr == 1) { fxSsr = if (it) 1 else 0; syncPost() }
        addCheck("GTAO تظليل أفقي", fxGtao == 1) { fxGtao = if (it) 1 else 0; syncPost() }
        addCheck("Bloom + Sun Shafts", fxBloom == 1) { fxBloom = if (it) 1 else 0; syncPost() }
        addSlider("كثافة المرور (Traffic)", 0f, 1.0f, trafficDensity, "%.2f") { trafficDensity = it; syncCity() }
        addSlider("سرعة المرور (Speed)", 0f, 2.5f, trafficSpeed, "%.2fx") { trafficSpeed = it; syncCity() }
        addSlider("نطاق تدفق المدينة (Chunks)", 1f, 4f, streamRadius, "%.0f") { streamRadius = it; syncCity() }
        addCheck("GPU LOD System (75m)", enableLOD == 1) { enableLOD = if (it) 1 else 0; syncCity() }
        val btnNewCity = Button(this).apply {
            text = "🏙️ توليد مدينة إجرائية جديدة (New Seed)"
            setTextColor(Color.parseColor("#090B0F"))
            backgroundTintList = android.content.res.ColorStateList.valueOf(Color.parseColor("#F59E0B"))
            setOnClickListener { nativeRegenerateCity((System.currentTimeMillis() and 0x7FFFFFFF).toInt()) }
        }
        panelContent.addView(btnNewCity)

        val exports = listOf(1 to "Albedo 2K PNG", 2 to "Normal 2K PNG", 3 to "Height 2K PNG", 4 to "Roughness 2K PNG")
        exports.forEach { (mode, label) ->
            val btn = Button(this).apply {
                text = "تصدير $label"
                textSize = 11f
                setOnClickListener { saveExportedMap(mode, label) }
            }
            container.addView(btn)
        }
    }

    private fun saveExportedMap(mode: Int, label: String) {
        val rgba = nativeExportPbrMap(mode)
        if (rgba.size < 2048 * 2048 * 4) return
        val bmp = Bitmap.createBitmap(2048, 2048, Bitmap.Config.ARGB_8888)
        bmp.copyPixelsFromBuffer(ByteBuffer.wrap(rgba))
        val name = "highway_pbr_${mode}_2048.png"
        val cv = ContentValues().apply {
            put(MediaStore.Images.Media.DISPLAY_NAME, name)
            put(MediaStore.Images.Media.MIME_TYPE, "image/png")
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                put(MediaStore.Images.Media.RELATIVE_PATH, Environment.DIRECTORY_PICTURES + "/HighwayVulkan")
            }
        }
        val uri = contentResolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, cv)
        if (uri != null) {
            contentResolver.openOutputStream(uri)?.use { bmp.compress(Bitmap.CompressFormat.PNG, 100, it) }
            Toast.makeText(this, "تم حفظ $name", Toast.LENGTH_SHORT).show()
        }
    }

    private fun syncBake() = nativeSetBakeParams(macroCrack, microCrack, warpStrength, tarAmount, edgeChip, dirtFill, paintWear)
    private fun syncRoad() = nativeSetRoadParams(pomDepth, normalStrength, detailStrength, wetness)
    private fun syncSun() = nativeSetSunParams(sunElev, sunAzim, cloudShadow)
    private fun syncPost() = nativeSetPostParams(fxTaa, fxSsr, fxGtao, fxBloom, bloomStrength, dofAmount)
    private fun syncCity() = nativeSetCityParams(trafficDensity, trafficSpeed, enableLOD, streamRadius.toInt())
    private fun syncAllToNative() { syncBake(); syncRoad(); syncSun(); syncPost(); syncCity() }

    override fun surfaceCreated(holder: SurfaceHolder) {
        if (nativeInit(holder.surface, assets)) {
            running = true
            Choreographer.getInstance().postFrameCallback(this)
        }
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        nativeResize(holder.surface, width, height)
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        running = false
        Choreographer.getInstance().removeFrameCallback(this)
        nativeDestroy()
    }

    override fun doFrame(frameTimeNanos: Long) {
        if (!running) return
        nativeRender()
        hudTick++
        if (hudTick % 15 == 0) {
            hudStats.text = nativeGetHudStats()
        }
        Choreographer.getInstance().postFrameCallback(this)
    }
}

// SPDX-License-Identifier: GPL-3.0-or-later
package org.citra.citra_emu.display

import android.app.Activity
import android.graphics.Rect
import android.view.SurfaceView
import android.view.View
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.lifecycleScope
import androidx.lifecycle.repeatOnLifecycle
import androidx.preference.PreferenceManager
import androidx.window.layout.FoldingFeature
import androidx.window.layout.WindowInfoTracker
import kotlinx.coroutines.flow.collect
import kotlinx.coroutines.launch
import org.citra.citra_emu.NativeLibrary
import org.citra.citra_emu.features.settings.model.CitraSettings
import org.citra.citra_emu.features.settings.model.IntSetting
import org.citra.citra_emu.overlay.InputOverlay
import org.citra.citra_emu.utils.EmulationMenuSettings

/**
 * Tracks the emulation surface, not the physical display's maximum resolution:
 * Android may resize or re-create the activity during a fold/unfold transition.
 * Hinge coordinates are relative to the app window; convert them to the surface
 * and normalize before sending them to the native framebuffer layout.
 */
class FoldableLayoutController(
    private val activity: Activity,
    owner: LifecycleOwner,
    private val surface: SurfaceView,
    private val overlay: InputOverlay
) {
    private val preferences = PreferenceManager.getDefaultSharedPreferences(activity)
    private var foldingFeature: FoldingFeature? = null
    private var lastSpec: Spec? = null

    val preferenceMode: Int
        get() = preferences.getInt(PREF, OFF).coerceIn(OFF, FORCE_TABLETOP)

    private val layoutListener = View.OnLayoutChangeListener { _, _, _, _, _, _, _, _, _ ->
        refresh()
    }

    private val observation = owner.lifecycleScope.launch {
        owner.repeatOnLifecycle(Lifecycle.State.STARTED) {
            WindowInfoTracker.getOrCreate(activity).windowLayoutInfo(activity).collect { info ->
                foldingFeature = info.displayFeatures.filterIsInstance<FoldingFeature>()
                    .firstOrNull {
                        it.state == FoldingFeature.State.HALF_OPENED || it.isSeparating
                    }
                refresh()
            }
        }
    }

    init {
        surface.addOnLayoutChangeListener(layoutListener)
        overlay.addOnLayoutChangeListener(layoutListener)
        refresh()
    }

    fun setMode(mode: Int) {
        preferences.edit().putInt(PREF, mode.coerceIn(OFF, FORCE_TABLETOP)).apply()
        refresh()
    }

    fun refresh() {
        val mode = preferenceMode
        val activeSettings = CitraSettings.activeSettings
        val stereoMode = activeSettings.get(IntSetting.STEREOSCOPIC_3D_MODE)
        val stereoDisplay = activeSettings.get(IntSetting.RENDER_3D_WHICH_DISPLAY)
        val primaryStereo = stereoMode != StereoMode.OFF.int &&
            (stereoDisplay == StereoWhichDisplay.BOTH.int ||
                stereoDisplay == StereoWhichDisplay.PRIMARY_ONLY.int)

        if (mode == OFF || primaryStereo) {
            applyNative(Spec(OFF, 0, 0))
            overlay.setFoldableControlSlots(null, 0, 0)
            return
        }

        val width = surface.width
        val height = surface.height
        if (width <= 0 || height <= 0) return

        val surfaceLocation = IntArray(2)
        surface.getLocationInWindow(surfaceLocation)
        val reportedFold = foldingFeature?.let { feature ->
            val horizontal = feature.orientation == FoldingFeature.Orientation.HORIZONTAL
            val axisLength = if (horizontal) height else width
            val origin = if (horizontal) surfaceLocation[1] else surfaceLocation[0]
            val bounds = feature.bounds
            // Discard stale layout information if it does not span the new surface.
            val spansSurface = if (horizontal) {
                bounds.width().toLong() * 100 >= width.toLong() * 80
            } else {
                bounds.height().toLong() * 100 >= height.toLong() * 80
            }
            if (!spansSurface) return@let null

            // Include a small crease clearance even for a zero-thickness folding feature.
            val clearance = (6 * activity.resources.displayMetrics.density).toInt()
            val start = (if (horizontal) bounds.top else bounds.left) - origin - clearance
            val end = (if (horizontal) bounds.bottom else bounds.right) - origin + clearance
            val normalizedStart = normalize(start, axisLength)
            val normalizedEnd = normalize(end, axisLength)
            if (normalizedStart < 1500 || normalizedEnd > 8500 ||
                normalizedStart > normalizedEnd
            ) {
                return@let null
            }
            Spec(if (horizontal) HORIZONTAL else VERTICAL, normalizedStart, normalizedEnd)
        }

        val spec = if (mode == FORCE_TABLETOP) {
            reportedFold?.takeIf { it.mode == HORIZONTAL } ?: Spec(HORIZONTAL, 4900, 5100)
        } else {
            reportedFold ?: Spec(AUTO, 0, 0)
        }
        applyNative(spec.copy(reserveControls = EmulationMenuSettings.showOverlay))

        val overlayLocation = IntArray(2)
        overlay.getLocationInWindow(overlayLocation)
        val surfaceLeft = surfaceLocation[0] - overlayLocation[0]
        val surfaceTop = surfaceLocation[1] - overlayLocation[1]

        // Pass the exact overlap between the emulation view and input overlay to
        // native geometry. The renderer and controls use the same pane divisions.
        // Clipping happens before the slot calculation, so cutouts cannot slide
        // buttons into either game screen.
        val visible = Rect(0, 0, width, height)
        if (!visible.intersect(
                -surfaceLeft, -surfaceTop,
                overlay.width - surfaceLeft, overlay.height - surfaceTop
            )
        ) {
            visible.setEmpty()
        }
        val slots = NativeLibrary.getAndroidFoldableControlSlots(
            width, height, spec.mode, spec.start, spec.end,
            EmulationMenuSettings.swapScreens,
            visible.left, visible.top, visible.right, visible.bottom
        )
        if (slots.size == 17 * 4) {
            val rects = List(17) { index ->
                val i = index * 4
                val rect = Rect(slots[i], slots[i + 1], slots[i + 2], slots[i + 3])
                if (!rect.isEmpty) rect.offset(surfaceLeft, surfaceTop)
                rect
            }
            overlay.setFoldableControlSlots(rects, -surfaceLeft, -surfaceTop)
        }
    }

    fun close() {
        observation.cancel()
        surface.removeOnLayoutChangeListener(layoutListener)
        overlay.removeOnLayoutChangeListener(layoutListener)
        applyNative(Spec(OFF, 0, 0))
    }

    private fun applyNative(spec: Spec) {
        if (spec == lastSpec) return
        lastSpec = spec
        NativeLibrary.setAndroidFoldableLayout(
            spec.mode, spec.start, spec.end, spec.reserveControls
        )
    }

    private data class Spec(
        val mode: Int,
        val start: Int,
        val end: Int,
        val reserveControls: Boolean = false
    )

    companion object {
        const val OFF = 0
        const val AUTO = 1
        const val FORCE_TABLETOP = 2
        private const val HORIZONTAL = 2
        private const val VERTICAL = 3
        private const val PREF = "foldable_auto_layout_mode"

        private fun normalize(value: Int, length: Int): Int =
            (value.toLong() * 10000 / length).coerceIn(0, 10000).toInt()
    }
}

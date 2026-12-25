// SPDX-License-Identifier: GPL-3.0-or-later
package org.citra.citra_emu.display

import android.annotation.SuppressLint
import android.graphics.Color
import android.view.Gravity
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import androidx.core.content.ContextCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.lifecycleScope
import androidx.lifecycle.repeatOnLifecycle
import androidx.window.area.WindowAreaCapability
import androidx.window.area.WindowAreaController
import androidx.window.area.WindowAreaInfo
import androidx.window.area.WindowAreaPresentationSessionCallback
import androidx.window.area.WindowAreaSessionPresenter
import androidx.window.core.ExperimentalWindowApi
import kotlinx.coroutines.flow.collect
import kotlinx.coroutines.launch
import org.citra.citra_emu.NativeLibrary
import org.citra.citra_emu.R
import org.citra.citra_emu.activities.EmulationActivity
import org.citra.citra_emu.utils.EmulationMenuSettings
import org.citra.citra_emu.utils.Log

/**
 * Presents touch-only shoulder buttons on a device's rear-facing window area.
 * Android/OEM support is required: do not attempt to turn on arbitrary displays.
 *
 * The AndroidX 1.3 rear presentation API is also used by the open-source
 * tahirwrth/azahar-fold project; this implementation is independent.
 */
@OptIn(ExperimentalWindowApi::class)
class CoverShoulderController(
    private val activity: EmulationActivity,
    owner: LifecycleOwner,
    private val onActive: (Boolean) -> Unit
) {
    private val controller = runCatching { WindowAreaController.getOrCreate() }.getOrNull()
    private var availableArea: WindowAreaInfo? = null
    private var presenter: WindowAreaSessionPresenter? = null
    private var requested = false
    private var generation = 0
    private val held = mutableSetOf<Int>()
    private val zones = mutableMapOf<Int, View>()

    private val observation = owner.lifecycleScope.launch {
        owner.repeatOnLifecycle(Lifecycle.State.STARTED) {
            controller?.windowAreaInfos?.collect { areas ->
                availableArea = areas.firstOrNull {
                    it.type == WindowAreaInfo.Type.TYPE_REAR_FACING &&
                        it.getCapability(WindowAreaCapability.Operation.OPERATION_PRESENT_ON_AREA)
                            .status == WindowAreaCapability.Status.WINDOW_AREA_STATUS_AVAILABLE
                }
            }
        }
    }

    fun toggle() {
        if (requested) {
            stop()
            return
        }
        val area = availableArea
        val platformController = controller
        if (area == null || platformController == null) {
            Toast.makeText(activity, R.string.cover_shoulders_unavailable, Toast.LENGTH_LONG).show()
            return
        }
        requested = true
        val token = ++generation
        // Prevent Azahar's game-video presentation from taking over the rear display.
        activity.secondaryDisplayManager.forceHiddenForCoverControls = true
        activity.secondaryDisplayManager.performUpdateDisplay()
        try {
            platformController.presentContentOnWindowArea(
                token = area.token,
                activity = activity,
                executor = ContextCompat.getMainExecutor(activity),
                windowAreaPresentationSessionCallback =
                    object : WindowAreaPresentationSessionCallback {
                        override fun onSessionStarted(session: WindowAreaSessionPresenter) {
                            if (generation != token || !requested) {
                                session.close()
                                return
                            }
                            presenter = session
                            try {
                                session.setContentView(buildControls(session, token))
                                onActive(true)
                            } catch (e: Exception) {
                                Log.error("[CoverShoulders] Could not create controls: ${e.message}")
                                stop()
                            }
                        }

                        override fun onContainerVisibilityChanged(isVisible: Boolean) {
                            if (generation != token) return
                            if (!isVisible) releaseButtons()
                            onActive(isVisible && requested)
                        }

                        override fun onSessionEnded(t: Throwable?) {
                            if (generation != token) return
                            if (t != null) {
                                Log.warning("[CoverShoulders] Rear display ended: ${t.message}")
                                Toast.makeText(
                                    activity, R.string.cover_shoulders_unavailable, Toast.LENGTH_LONG
                                ).show()
                            }
                            presenter = null
                            stop()
                        }
                    }
            )
        } catch (e: Exception) {
            Log.warning("[CoverShoulders] Rear display not available: ${e.message}")
            stop()
            Toast.makeText(activity, R.string.cover_shoulders_unavailable, Toast.LENGTH_LONG).show()
        }
    }

    fun releaseButtons() {
        // Release only the shoulder buttons this view marked as held.
        if (NativeLibrary.isRunning()) {
            held.forEach {
                NativeLibrary.onGamePadEvent(
                    NativeLibrary.TOUCHSCREEN_DEVICE, it, NativeLibrary.ButtonState.RELEASED
                )
            }
        }
        held.clear()
        zones.values.forEach { it.setBackgroundColor(IDLE_COLOR) }
    }

    fun stop() {
        if (!requested && presenter == null) return
        ++generation // invalidate any delayed platform callback
        requested = false
        releaseButtons()
        zones.clear()
        onActive(false)
        val session = presenter
        presenter = null
        try {
            session?.close()
        } catch (e: Exception) {
            Log.warning("[CoverShoulders] Error closing rear display: ${e.message}")
        } finally {
            activity.secondaryDisplayManager.forceHiddenForCoverControls = false
            if (activity.lifecycle.currentState.isAtLeast(Lifecycle.State.STARTED)) {
                activity.secondaryDisplayManager.updateDisplay()
            }
        }
    }

    fun close() {
        observation.cancel()
        stop()
    }

    private fun buildControls(session: WindowAreaSessionPresenter, token: Int): View {
        val ctx = session.context
        val root = LinearLayout(ctx).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.BLACK)
            isMotionEventSplittingEnabled = true
        }
        // The cover screen faces away from the player, so shoulder sides are mirrored.
        val controls = listOf(
            listOf("ZR" to NativeLibrary.ButtonType.BUTTON_ZR, "ZL" to NativeLibrary.ButtonType.BUTTON_ZL),
            listOf("R" to NativeLibrary.ButtonType.TRIGGER_R, "L" to NativeLibrary.ButtonType.TRIGGER_L)
        )
        for (pair in controls) {
            val row = LinearLayout(ctx).apply {
                orientation = LinearLayout.HORIZONTAL
                isMotionEventSplittingEnabled = true
            }
            root.addView(
                row,
                LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f)
            )
            for ((label, id) in pair) {
                val zone = TextView(ctx).apply {
                    text = label
                    contentDescription = label
                    textSize = 32f
                    gravity = Gravity.CENTER
                    setTextColor(Color.WHITE)
                    setBackgroundColor(IDLE_COLOR)
                    isClickable = true
                }
                val params = LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1f)
                val gap = (4 * ctx.resources.displayMetrics.density).toInt()
                params.setMargins(gap, gap, gap, gap)
                row.addView(zone, params)
                zones[id] = zone
                bindHold(zone, id, token)
            }
        }
        return root
    }

    @SuppressLint("ClickableViewAccessibility")
    private fun bindHold(zone: View, button: Int, token: Int) {
        var pointer = -1
        zone.setOnTouchListener { view, event ->
            if (generation != token || !requested) return@setOnTouchListener false
            if (pointer != -1 && button !in held) pointer = -1
            val pointerId = event.getPointerId(event.actionIndex)
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                    if (pointer == -1 && NativeLibrary.isRunning()) {
                        pointer = pointerId
                        held.add(button)
                        view.setBackgroundColor(PRESSED_COLOR)
                        view.requestUnbufferedDispatch(event)
                        NativeLibrary.onGamePadEvent(
                            NativeLibrary.TOUCHSCREEN_DEVICE, button, NativeLibrary.ButtonState.PRESSED
                        )
                        if (EmulationMenuSettings.hapticFeedback) {
                            view.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY)
                        }
                    }
                }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL -> {
                    if (pointer == pointerId || event.actionMasked == MotionEvent.ACTION_CANCEL) {
                        pointer = -1
                        view.setBackgroundColor(IDLE_COLOR)
                        if (held.remove(button) && NativeLibrary.isRunning()) {
                            NativeLibrary.onGamePadEvent(
                                NativeLibrary.TOUCHSCREEN_DEVICE, button, NativeLibrary.ButtonState.RELEASED
                            )
                        }
                    }
                }
            }
            true
        }
    }

    private companion object {
        const val IDLE_COLOR = 0xff24272a.toInt()
        const val PRESSED_COLOR = 0xff397fa3.toInt()
    }
}

/*
Copyright (C) Max Kastanas 2012
Copyright (C) Rhn 2026
 */
package com.max2idea.android.qube.main;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.util.AttributeSet;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;

import com.max2idea.android.qube.machine.MachineAction;


// draws the guest framebuffer and turns touch and mouse input into relative usb mouse events
public class QubeQGESurface extends View implements View.OnTouchListener {
    private static final String TAG = "QubeQGESurface";

    private static final float MAX_ZOOM = 6f;

    MouseState mouseState = new MouseState();
    // true from ACTION_DOWN until the finger has moved past the touch slop
    private boolean firstTouch = false;
    private final float touchSlop;

    private final QubeQGEActivity QGEActivity;
    private final PointerAcceleration pointerAcceleration;
    private final Paint framePaint = new Paint(Paint.FILTER_BITMAP_FLAG);
    private final Matrix frameMatrix = new Matrix();
    private Bitmap frameBitmap;

    // Magnifier, zoom 1 is the normal fit-to-view picture, pan is how far the picture is
    // shifted from the view center, in view pixels
    private boolean zoomMode = false;
    private float zoom = 1f;
    private float panX = 0f;
    private float panY = 0f;

    // Two finger zoom/pan gesture, swallows all touch events until the last finger is up
    private boolean gestureActive = false;
    private boolean gestureHasBaseline = false;
    private boolean gestureScaling = false;
    private float gestureStartSpan = 0f;
    private float gestureLastSpan = 0f;
    private float gestureLastX = 0f;
    private float gestureLastY = 0f;
    private final float[] fingers = new float[3];
    private final int[] tmpLocation = new int[2];
    // last position of a physical mouse, its movement is sent as the difference
    private float mouseX = 0f;
    private float mouseY = 0f;

    public QubeQGESurface(QubeQGEActivity QGEActivity, Context context) {
        super(context);
        this.QGEActivity = QGEActivity;
        this.pointerAcceleration = new PointerAcceleration(context);
        this.touchSlop = ViewConfiguration.get(context).getScaledTouchSlop();
        setOnTouchListener(this);
        setOnGenericMotionListener(new ExternalMouseListener());
        setFocusable(true);
        setFocusableInTouchMode(true);
    }

    public void reloadPointerSpeed() {
        pointerAcceleration.reload(getContext());
    }

    public void setFrameBitmap(Bitmap bitmap) {
        boolean sizeChanged = frameBitmap == null || bitmap == null
                || frameBitmap.getWidth() != bitmap.getWidth()
                || frameBitmap.getHeight() != bitmap.getHeight();
        frameBitmap = bitmap;
        if (sizeChanged) {
            // the guest changed resolution, the old zoom no longer points at anything
            zoom = 1f;
            panX = 0f;
            panY = 0f;
        }
        requestLayout();
        postInvalidate();
    }

    public boolean isZoomMode() {
        return zoomMode;
    }

    public void setZoomMode(boolean enabled) {
        if (zoomMode == enabled)
            return;
        zoomMode = enabled;
        if (!enabled) {
            gestureActive = false;
            gestureHasBaseline = false;
            zoom = 1f;
            panX = 0f;
            panY = 0f;
        }
        invalidate();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (frameBitmap == null)
            return;
        updateFrameMatrix();
        canvas.drawBitmap(frameBitmap, frameMatrix, framePaint);
    }

    // Maps framebuffer to view coords, fit and center, then magnifier zoom/pan
    private void updateFrameMatrix() {
        if (frameBitmap == null)
            return;
        float vw = getWidth();
        float vh = getHeight();
        if (vw <= 0f || vh <= 0f)
            return;
        float bw = frameBitmap.getWidth();
        float bh = frameBitmap.getHeight();
        float scale = frameScale();
        // keep the picture from being dragged off screen, an axis that fits stays centered
        float maxPanX = Math.max(0f, (bw * scale - vw) / 2f);
        float maxPanY = Math.max(0f, (bh * scale - vh) / 2f);
        panX = Math.max(-maxPanX, Math.min(maxPanX, panX));
        panY = Math.max(-maxPanY, Math.min(maxPanY, panY));
        frameMatrix.setScale(scale, scale);
        frameMatrix.postTranslate((vw - bw * scale) / 2f + panX, (vh - bh * scale) / 2f + panY);
    }

    // view pixels per framebuffer pixel
    private float frameScale() {
        if (frameBitmap == null || getWidth() <= 0 || getHeight() <= 0)
            return 1f;
        float sx = (float) getWidth() / frameBitmap.getWidth();
        float sy = (float) getHeight() / frameBitmap.getHeight();
        return Math.min(sx, sy) * zoom;
    }

    public void onTouchProcess(MotionEvent event) {
        if (zoomMode && handleZoomGesture(event))
            return;
        int action = event.getActionMasked();
        float x = event.getX();
        float y = event.getY();
        processMouseMovement(action, event.getToolType(0), x, y);
        processMouseButton(event, action, x, y);
    }

    // Two fingers, pinch zooms, moving them together scrolls, fingers only (no mouse/stylus)
    // Returns true when the event was consumed by the gesture
    private boolean handleZoomGesture(MotionEvent event) {
        if (frameBitmap == null)
            return false;
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                gestureActive = false; // a new touch always starts clean
                return false;
            case MotionEvent.ACTION_POINTER_DOWN:
                if (!gestureActive && event.getToolType(0) == MotionEvent.TOOL_TYPE_FINGER)
                    startGesture(event);
                else if (gestureActive)
                    setBaseline(event, -1); // another finger joined, centroid jumps
                return gestureActive;
            case MotionEvent.ACTION_MOVE:
                if (!gestureActive)
                    return false;
                updateGesture(event);
                return true;
            case MotionEvent.ACTION_POINTER_UP:
                if (!gestureActive)
                    return false;
                setBaseline(event, event.getActionIndex()); // rebase without the lifted finger
                return true;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                if (!gestureActive)
                    return false;
                gestureActive = false;
                gestureHasBaseline = false;
                // the up of the first finger never reaches the normal path, so reset what it needs
                mouseState.mouseUp = true;
                mouseState.lastMouseButtonDown = -1;
                firstTouch = false;
                pointerAcceleration.clear();
                return true;
            default:
                return gestureActive;
        }
    }

    private void startGesture(MotionEvent event) {
        gestureActive = true;
        gestureScaling = false;
        // whatever the first finger had started must not turn into a click
        mouseState.down_pending = false;
        if (mouseState.buttonSent) {
            guessMouseButtonUp();
            mouseState.buttonSent = false;
        }
        mouseState.lastMouseButtonDown = -1;
        firstTouch = false;
        pointerAcceleration.clear();
        setBaseline(event, -1);
        gestureStartSpan = gestureLastSpan;
    }

    private void updateGesture(MotionEvent event) {
        if (!measureFingers(event, -1, fingers)) {
            gestureHasBaseline = false; // down to one finger, wait for another
            return;
        }
        if (!gestureHasBaseline) {
            setBaseline(event, -1);
            return;
        }
        float cx = fingers[0];
        float cy = fingers[1];
        float span = fingers[2];
        // small span changes while scrolling must not zoom, so zoom starts after some slop
        if (!gestureScaling && Math.abs(span - gestureStartSpan) > touchSlop)
            gestureScaling = true;
        float factor = (gestureScaling && gestureLastSpan > 0f) ? span / gestureLastSpan : 1f;

        panX += cx - gestureLastX;
        panY += cy - gestureLastY;
        if (factor != 1f)
            zoomAbout(factor, cx, cy);
        gestureLastX = cx;
        gestureLastY = cy;
        gestureLastSpan = span;
        invalidate();
    }

    // Zooms around a point in view coordinates, the picture under that point stays put
    private void zoomAbout(float factor, float fx, float fy) {
        float newZoom = Math.max(1f, Math.min(MAX_ZOOM, zoom * factor));
        float applied = newZoom / zoom;
        panX = applied * panX + (1f - applied) * (fx - getWidth() / 2f);
        panY = applied * panY + (1f - applied) * (fy - getHeight() / 2f);
        zoom = newZoom;
    }

    private void setBaseline(MotionEvent event, int skipIndex) {
        if (measureFingers(event, skipIndex, fingers)) {
            gestureLastX = fingers[0];
            gestureLastY = fingers[1];
            gestureLastSpan = fingers[2];
            gestureHasBaseline = true;
        } else {
            gestureHasBaseline = false;
        }
    }

    // out = {centroid x, centroid y, average finger distance from the centroid}, in view
    // coordinates. False when fewer than two fingers are left. skipIndex is a lifted finger.
    private boolean measureFingers(MotionEvent event, int skipIndex, float[] out) {
        // finger events always arrive in window coordinates
        getLocationInWindow(tmpLocation);
        int offsetX = tmpLocation[0];
        int offsetY = tmpLocation[1];
        int n = event.getPointerCount();
        float sx = 0f;
        float sy = 0f;
        int count = 0;
        for (int i = 0; i < n; i++) {
            if (i == skipIndex)
                continue;
            sx += event.getX(i) - offsetX;
            sy += event.getY(i) - offsetY;
            count++;
        }
        if (count < 2)
            return false;
        float cx = sx / count;
        float cy = sy / count;
        float span = 0f;
        for (int i = 0; i < n; i++) {
            if (i == skipIndex)
                continue;
            span += (float) Math.hypot(event.getX(i) - offsetX - cx, event.getY(i) - offsetY - cy);
        }
        out[0] = cx;
        out[1] = cy;
        out[2] = span / count;
        return true;
    }

    private void moveByMouse(float x, float y) {
        float scale = frameScale();
        QGEActivity.sendRelativeMove((x - mouseX) / scale, (y - mouseY) / scale);
        mouseX = x;
        mouseY = y;
    }

    private void processMouseMovement(int action, int toolType, float x, float y) {
        if (action != MotionEvent.ACTION_MOVE)
            return;
        if (toolType == MotionEvent.TOOL_TYPE_MOUSE) {
            moveByMouse(x, y);
            return;
        }
        if (mouseState.mouseUp) {
            mouseState.old_x = x;
            mouseState.old_y = y;
            mouseState.mouseUp = false;
            pointerAcceleration.clear();
        }
        if (firstTouch) {
            // the panel holds back the first slop of movement and sends it as one jump so swallow it
            if (Math.hypot(x - mouseState.down_x, y - mouseState.down_y) < touchSlop)
                return;
            firstTouch = false;
            mouseState.old_x = x;
            mouseState.old_y = y;
            return;
        }
        // zoomed in the cursor is drawn bigger so it moves slower to keep the same feel
        float divisor = 1f;
        if (zoomMode) divisor = zoom;
        float dx = pointerAcceleration.updateDx((x - mouseState.old_x) / divisor);
        float dy = pointerAcceleration.updateDy((y - mouseState.old_y) / divisor);
        QGEActivity.sendRelativeMove(dx, dy);
        mouseState.old_x = x;
        mouseState.old_y = y;
    }

    private void processMouseButton(MotionEvent event, int action, float x, float y) {
        processPendingMouseButtonDown(action, x, y);
        int mouseButton = getMouseButton(event);

        if (action == MotionEvent.ACTION_UP) {
            // the button state may be gone on up so guess it when missing
            if (mouseButton != 0)
                QGEActivity.sendMouseEvent(mouseButton, false);
            else
                guessMouseButtonUp();
            mouseState.lastMouseButtonDown = -1;
            mouseState.buttonSent = false;
            mouseState.mouseUp = true;
            pointerAcceleration.clear();
        } else if (action == MotionEvent.ACTION_DOWN) {
            boolean mouse = event.getToolType(0) == MotionEvent.TOOL_TYPE_MOUSE;
            if (mouseButton == 0 && !mouse)
                mouseButton = Config.MOUSE_BUTTON_LEFT;
            if (mouse) {
                mouseX = x;
                mouseY = y;
                QGEActivity.sendMouseEvent(mouseButton, true);
                mouseState.buttonSent = true;
            } else {
                setPendingMouseDown(x, y, mouseButton);
                firstTouch = true;
            }
            mouseState.lastMouseButtonDown = mouseButton;
        }
    }

    private void processPendingMouseButtonDown(int action, float x, float y) {
        long delta = System.currentTimeMillis() - mouseState.down_event_time;
        if (mouseState.down_pending
                && (Math.abs(x - mouseState.down_x) < 20 && Math.abs(y - mouseState.down_y) < 20)
                && ((action == MotionEvent.ACTION_MOVE && delta > 400)
                || action == MotionEvent.ACTION_UP)) {
            QGEActivity.sendMouseEvent(mouseState.down_mouse_button, true);
            mouseState.buttonSent = true;
            mouseState.down_pending = false;
        } else if (delta > 400) {
            mouseState.down_pending = false;
        }
    }

    private int getMouseButton(MotionEvent event) {
        int mouseButton = 0;
        if (event.getButtonState() == MotionEvent.BUTTON_PRIMARY)
            mouseButton = Config.MOUSE_BUTTON_LEFT;
        else if (event.getButtonState() == MotionEvent.BUTTON_SECONDARY)
            mouseButton = Config.MOUSE_BUTTON_RIGHT;
        else if (event.getButtonState() == MotionEvent.BUTTON_TERTIARY)
            mouseButton = Config.MOUSE_BUTTON_MIDDLE;
        return mouseButton;
    }

    private void guessMouseButtonUp() {
        // release the last pressed button or all of them
        if (mouseState.lastMouseButtonDown > 0) {
            QGEActivity.sendMouseEvent(mouseState.lastMouseButtonDown, false);
        } else {
            QGEActivity.sendMouseEvent(Config.MOUSE_BUTTON_LEFT, false);
            QGEActivity.sendMouseEvent(Config.MOUSE_BUTTON_RIGHT, false);
            QGEActivity.sendMouseEvent(Config.MOUSE_BUTTON_MIDDLE, false);
        }
    }

    private void setPendingMouseDown(float x, float y, int mouseButton) {
        mouseState.down_pending = true;
        mouseState.down_x = x;
        mouseState.down_y = y;
        mouseState.down_mouse_button = mouseButton;
        mouseState.down_event_time = System.currentTimeMillis();
    }

    // a physical mouse is handled here and everything else goes to the activity as trackpad input
    public boolean onTouch(View v, MotionEvent event) {
        if (event.getToolType(0) != MotionEvent.TOOL_TYPE_MOUSE)
            return false;
        onTouchProcess(event);
        return true;
    }

    class MouseState {
        public float old_x = 0;
        public float old_y = 0;
        public float down_x = 0;
        public float down_y = 0;
        public int down_mouse_button = 0;
        public long down_event_time = 0;
        private boolean mouseUp = true;
        private int lastMouseButtonDown = -1;
        private boolean down_pending = false;
        // true once a button press was really sent to the guest and not only pending
        private boolean buttonSent = false;
    }

    class ExternalMouseListener implements View.OnGenericMotionListener {

        @Override
        public boolean onGenericMotion(View v, MotionEvent event) {
            if (event.getSource() != InputDevice.SOURCE_MOUSE)
                return false;
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_SCROLL:
                    QGEActivity.sendScroll(event.getAxisValue(MotionEvent.AXIS_VSCROLL, 0));
                    return true;
                case MotionEvent.ACTION_HOVER_ENTER:
                    mouseX = event.getX();
                    mouseY = event.getY();
                    return true;
                case MotionEvent.ACTION_HOVER_MOVE:
                    moveByMouse(event.getX(), event.getY());
                    return true;
                default:
                    return false;
            }
        }
    }
}

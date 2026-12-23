package no.atsmini.remote;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.bluetooth.*;
import android.bluetooth.le.*;
import android.content.*;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;
import android.os.ParcelUuid;
import android.util.Base64;
import android.webkit.*;

import org.json.JSONObject;

import java.io.*;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.concurrent.*;

/** The web app in a WebView, with Wi-Fi and Bluetooth transports behind window.Native. */
@SuppressLint("MissingPermission")
public class MainActivity extends Activity {
    // Nordic UART service of the radio
    private static final UUID SERVICE = UUID.fromString("6E400001-B5A3-F393-E0A9-E50E24DCCA9E");
    private static final UUID RX = UUID.fromString("6E400002-B5A3-F393-E0A9-E50E24DCCA9E");
    private static final UUID TX = UUID.fromString("6E400003-B5A3-F393-E0A9-E50E24DCCA9E");
    private static final UUID CCCD = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");

    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final LinkedBlockingQueue<String> replies = new LinkedBlockingQueue<>();
    private final Semaphore written = new Semaphore(0);
    private final ByteArrayOutputStream line = new ByteArrayOutputStream();

    private WebView web;
    private boolean useBle;
    private String host = "", auth = "";
    private BluetoothLeScanner scanner;
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic rx;
    private volatile boolean ready;
    private BroadcastReceiver bondReceiver;

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        web = new WebView(this);
        web.getSettings().setJavaScriptEnabled(true);
        web.getSettings().setDomStorageEnabled(true);
        web.setWebChromeClient(new WebChromeClient()); // confirm() dialogs
        web.addJavascriptInterface(new Bridge(), "Native"); // Only the bundled page is ever loaded
        web.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                return true;
            }
        });
        web.setBackgroundColor(0xff0b0f14);
        setContentView(web);
        web.loadUrl("file:///android_asset/app.html");
    }

    @Override
    protected void onDestroy() {
        closeBle();
        worker.shutdownNow();
        super.onDestroy();
    }

    private void js(String code) {
        runOnUiThread(() -> web.evaluateJavascript(code, null));
    }

    private void status(String text) {
        js("nativeStatus(" + JSONObject.quote(text) + ")");
    }

    private class Bridge {
        @JavascriptInterface
        public void connect(String kind, String address, String user, String password) {
            useBle = "ble".equals(kind);
            host = address;
            auth = user.isEmpty() ? "" : "Basic " + Base64.encodeToString((user + ":" + password).getBytes(StandardCharsets.UTF_8), Base64.NO_WRAP);
            closeBle();
            if (useBle) runOnUiThread(MainActivity.this::startBle);
            else js("nativeReady()");
        }

        @JavascriptInterface
        public void send(int id, String request) {
            worker.execute(() -> {
                String reply;
                try {
                    reply = useBle ? sendBle(id, request) : sendHttp(request);
                } catch (Exception e) {
                    reply = "{\"ok\":false,\"error\":" + JSONObject.quote(String.valueOf(e.getMessage())) + "}";
                }
                js("nativeReply(" + id + "," + JSONObject.quote(reply) + ")");
            });
        }
    }

    private String sendHttp(String request) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL("http://" + host + "/api").openConnection();
        c.setConnectTimeout(5000);
        c.setReadTimeout(25000);
        c.setDoOutput(true);
        c.setRequestProperty("Content-Type", "application/json");
        if (!auth.isEmpty()) c.setRequestProperty("Authorization", auth);
        try (OutputStream out = c.getOutputStream()) {
            out.write(request.getBytes(StandardCharsets.UTF_8));
        }
        if (c.getResponseCode() != 200) throw new IOException("radio answered HTTP " + c.getResponseCode());
        try (InputStream in = c.getInputStream()) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buffer = new byte[4096];
            for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
            return out.toString("UTF-8");
        }
    }

    private String sendBle(int id, String request) throws Exception {
        if (!ready) throw new IOException("Bluetooth not connected");
        byte[] data = (request + "\n").getBytes(StandardCharsets.UTF_8);
        replies.clear();
        for (int at = 0; at < data.length; at += 100) {
            written.drainPermits();
            rx.setValue(Arrays.copyOfRange(data, at, Math.min(at + 100, data.length)));
            rx.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
            if (!gatt.writeCharacteristic(rx) || !written.tryAcquire(20, TimeUnit.SECONDS))
                throw new IOException("Bluetooth write failed");
        }
        long end = System.currentTimeMillis() + 25000;
        while (System.currentTimeMillis() < end) {
            String reply = replies.poll(500, TimeUnit.MILLISECONDS);
            if (reply != null && new JSONObject(reply).optInt("id") == id) return reply;
        }
        throw new IOException("no reply over Bluetooth");
    }

    private String[] permissions() {
        return Build.VERSION.SDK_INT >= 31
                ? new String[]{Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT}
                : new String[]{Manifest.permission.ACCESS_FINE_LOCATION};
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] names, int[] results) {
        for (int result : results)
            if (result != PackageManager.PERMISSION_GRANTED) {
                status("Bluetooth permission denied");
                return;
            }
        startBle();
    }

    private void startBle() {
        for (String p : permissions())
            if (checkSelfPermission(p) != PackageManager.PERMISSION_GRANTED) {
                requestPermissions(permissions(), 1);
                return;
            }
        BluetoothAdapter adapter = ((BluetoothManager) getSystemService(BLUETOOTH_SERVICE)).getAdapter();
        if (adapter == null || !adapter.isEnabled()) {
            status("Turn Bluetooth on and try again");
            return;
        }
        scanner = adapter.getBluetoothLeScanner();
        status("searching for the radio…");
        scanner.startScan(
                Collections.singletonList(new ScanFilter.Builder().setServiceUuid(new ParcelUuid(SERVICE)).build()),
                new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), scan);
        web.postDelayed(() -> {
            if (scanner != null) {
                stopScan();
                status("Radio not found. Is Bluetooth set to Ad hoc?");
            }
        }, 12000);
    }

    private void stopScan() {
        if (scanner != null) scanner.stopScan(scan);
        scanner = null;
    }

    private final ScanCallback scan = new ScanCallback() {
        @Override
        public void onScanResult(int type, ScanResult result) {
            if (scanner == null) return;
            stopScan();
            status("connecting…");
            gatt = result.getDevice().connectGatt(MainActivity.this, false, callback, BluetoothDevice.TRANSPORT_LE);
        }
    };

    private void closeBle() {
        ready = false;
        stopScan();
        if (bondReceiver != null) {
            unregisterReceiver(bondReceiver);
            bondReceiver = null;
        }
        if (gatt != null) gatt.close();
        gatt = null;
    }

    /** Pair first: the radio only accepts commands over an authenticated link. */
    private void pair(BluetoothGatt g) {
        if (g.getDevice().getBondState() == BluetoothDevice.BOND_BONDED) {
            subscribe(g);
            return;
        }
        status("pairing: type the PIN shown on the radio");
        bondReceiver = new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent intent) {
                int bond = intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.BOND_NONE);
                if (bond == BluetoothDevice.BOND_BONDED) subscribe(g);
                else if (bond == BluetoothDevice.BOND_NONE) status("Pairing failed. Check the PIN.");
            }
        };
        registerReceiver(bondReceiver, new IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED));
        g.getDevice().createBond();
    }

    private void subscribe(BluetoothGatt g) {
        if (ready) return;
        BluetoothGattCharacteristic tx = g.getService(SERVICE).getCharacteristic(TX);
        g.setCharacteristicNotification(tx, true);
        BluetoothGattDescriptor d = tx.getDescriptor(CCCD);
        d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        g.writeDescriptor(d);
    }

    private final BluetoothGattCallback callback = new BluetoothGattCallback() {
        @Override
        public void onConnectionStateChange(BluetoothGatt g, int result, int state) {
            if (state == BluetoothProfile.STATE_CONNECTED) g.requestMtu(517);
            else if (state == BluetoothProfile.STATE_DISCONNECTED) {
                ready = false;
                status("Bluetooth disconnected. Tap here to reconnect.");
            }
        }

        @Override
        public void onMtuChanged(BluetoothGatt g, int mtu, int result) {
            g.discoverServices();
        }

        @Override
        public void onServicesDiscovered(BluetoothGatt g, int result) {
            if (g.getService(SERVICE) == null) {
                status("This device has no serial service");
                return;
            }
            rx = g.getService(SERVICE).getCharacteristic(RX);
            runOnUiThread(() -> pair(g));
        }

        @Override
        public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor d, int result) {
            if (result != BluetoothGatt.GATT_SUCCESS) {
                status("Could not subscribe to the radio");
                return;
            }
            ready = true;
            js("nativeReady()");
        }

        @Override
        public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic c, int result) {
            if (result == BluetoothGatt.GATT_SUCCESS) written.release();
        }

        @Override
        public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) {
            for (byte b : c.getValue()) {
                if (b != '\n') line.write(b);
                else {
                    String text = new String(line.toByteArray(), StandardCharsets.UTF_8).trim();
                    line.reset();
                    if (text.startsWith("{")) replies.add(text);
                }
            }
        }
    };
}

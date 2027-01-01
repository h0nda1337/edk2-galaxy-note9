// SPDX-License-Identifier: BSD-2-Clause-Patent
// Host tool only. Sign the temporary, test-only APK and verify it as Android 10.
import com.android.apksig.ApkSigner;
import com.android.apksig.ApkVerifier;
import java.io.BufferedReader;
import java.io.File;
import java.io.InputStreamReader;
import java.security.KeyStore;
import java.security.PrivateKey;
import java.security.cert.X509Certificate;
import java.util.Collections;

public final class SignTest {
    public static void main(String[] args) throws Exception {
        char[] password = new BufferedReader(new InputStreamReader(System.in)).readLine().toCharArray();
        KeyStore store = KeyStore.getInstance(new File("temporary.p12"), password);
        PrivateKey key = (PrivateKey)store.getKey("lab", password);
        X509Certificate cert = (X509Certificate)store.getCertificate("lab");
        ApkSigner.SignerConfig signer = new ApkSigner.SignerConfig.Builder(
            "lab", key, Collections.singletonList(cert)).build();
        File apk = new File("test.apk");
        new ApkSigner.Builder(Collections.singletonList(signer))
            .setInputApk(new File("base.apk")).setOutputApk(apk).setMinSdkVersion(29)
            .setV1SigningEnabled(false).setV2SigningEnabled(true)
            .setV3SigningEnabled(false).setV4SigningEnabled(false).build().sign();
        ApkVerifier.Result result = new ApkVerifier.Builder(apk)
            .setMinCheckedPlatformVersion(29).setMaxCheckedPlatformVersion(29).build().verify();
        if (!result.isVerified() || !result.isVerifiedUsingV2Scheme() ||
                !result.getSignerCertificates().equals(Collections.singletonList(cert))) {
            throw new IllegalStateException("APK verification failed");
        }
        System.out.println("Android 10 APK signature verified");
    }
}

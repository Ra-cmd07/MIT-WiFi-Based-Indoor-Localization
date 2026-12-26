/**
 * Google reCAPTCHA v2 Verification Service
 */

import axios from 'axios';

const RECAPTCHA_SECRET_KEY = process.env.RECAPTCHA_SECRET_KEY;
const RECAPTCHA_VERIFY_URL = 'https://www.google.com/recaptcha/api/siteverify';

interface RecaptchaVerificationResponse {
  success: boolean;
  challenge_ts?: string;
  hostname?: string;
  'error-codes'?: string[];
}

/**
 * Verify reCAPTCHA v2 token with Google
 */
export async function verifyRecaptcha(
  token: string,
  remoteIp?: string
): Promise<{ success: boolean; message: string }> {
  try {
    // ⚠️ TEMPORARY: Bypass reCAPTCHA for local Wi-Fi trilateration testing
    // TODO: Re-enable for production or add proper domain to reCAPTCHA console
    if (remoteIp && (remoteIp.startsWith('192.168.') || remoteIp.startsWith('127.0.') || remoteIp.includes('localhost'))) {
      console.log('⚠️ BYPASSING reCAPTCHA for local network IP:', remoteIp);
      return {
        success: true,
        message: 'reCAPTCHA bypassed for local network',
      };
    }

    if (!RECAPTCHA_SECRET_KEY) {
      console.error('❌ reCAPTCHA secret key not configured');
      return {
        success: false,
        message: 'reCAPTCHA not configured',
      };
    }

    if (!token) {
      return {
        success: false,
        message: 'reCAPTCHA token is required',
      };
    }

    console.log('🔍 Verifying reCAPTCHA v2 token...');

    // Send verification request to Google
    const params = new URLSearchParams({
      secret: RECAPTCHA_SECRET_KEY,
      response: token,
    });

    if (remoteIp) {
      params.append('remoteip', remoteIp);
    }

    const response = await axios.post<RecaptchaVerificationResponse>(
      RECAPTCHA_VERIFY_URL,
      params.toString(),
      {
        headers: {
          'Content-Type': 'application/x-www-form-urlencoded',
        },
      }
    );

    const data = response.data;

    if (!data.success) {
      console.error('❌ reCAPTCHA verification failed:', data['error-codes']);
      return {
        success: false,
        message: data['error-codes']?.join(', ') || 'reCAPTCHA verification failed',
      };
    }

    console.log(`✅ reCAPTCHA v2 verified successfully`);

    return {
      success: true,
      message: 'reCAPTCHA verified successfully',
    };
  } catch (error: any) {
    console.error('❌ Error verifying reCAPTCHA:', error.message);
    return {
      success: false,
      message: 'Failed to verify reCAPTCHA',
    };
  }
}

/**
 * Middleware-friendly reCAPTCHA verification
 */
export async function verifyRecaptchaMiddleware(
  token: string,
  ipAddress?: string
): Promise<boolean> {
  const result = await verifyRecaptcha(token, ipAddress);
  return result.success;
}

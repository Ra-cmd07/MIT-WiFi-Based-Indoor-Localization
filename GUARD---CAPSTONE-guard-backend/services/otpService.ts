/**
 * OTP Service
 * Handles OTP generation, storage, verification
 */

import pool from '../lib/db';
import { sendOTPEmail } from './emailService';

const OTP_EXPIRY_MINUTES = 5;
const MAX_OTP_ATTEMPTS = 5;

/**
 * Generate random 6-digit OTP
 */
export function generateOTP(): string {
  return Math.floor(100000 + Math.random() * 900000).toString();
}

/**
 * Create and send OTP to user's email
 */
export async function createAndSendOTP(
  userId: number,
  email: string,
  purpose: string = 'login',
  userName?: string
): Promise<{ success: boolean; message: string; otpId?: number }> {
  try {
    // Generate OTP
    const otpCode = generateOTP();
    
    // Calculate expiry time (5 minutes from now) in UTC
    const now = new Date();
    const expiresAt = new Date(now.getTime() + OTP_EXPIRY_MINUTES * 60 * 1000);
    
    // Convert to MySQL DATETIME format (YYYY-MM-DD HH:MM:SS) in local timezone
    const formatDateTime = (date: Date) => {
      const year = date.getFullYear();
      const month = String(date.getMonth() + 1).padStart(2, '0');
      const day = String(date.getDate()).padStart(2, '0');
      const hours = String(date.getHours()).padStart(2, '0');
      const minutes = String(date.getMinutes()).padStart(2, '0');
      const seconds = String(date.getSeconds()).padStart(2, '0');
      return `${year}-${month}-${day} ${hours}:${minutes}:${seconds}`;
    };
    
    const expiresAtStr = formatDateTime(expiresAt);

    console.log(`🔐 Creating OTP for user ${userId}, email: ${email}`);
    console.log(`📧 Generated OTP code: ${otpCode} (length: ${otpCode.length})`);
    console.log(`⏰ Current time: ${formatDateTime(now)}`);
    console.log(`⏰ Expires at: ${expiresAtStr} (${OTP_EXPIRY_MINUTES} minutes from now)`);

    // Delete any existing unverified OTPs for this user
    await pool.execute(
      'DELETE FROM otp_codes WHERE user_id = ? AND verified = FALSE',
      [userId]
    );

    // Store OTP in database
    const [result] = await pool.execute(
      `INSERT INTO otp_codes (user_id, email, code, purpose, expires_at) 
       VALUES (?, ?, ?, ?, ?)`,
      [userId, email, otpCode, purpose, expiresAtStr]
    ) as any[];

    const otpId = result.insertId;

    // Send OTP via email
    const emailSent = await sendOTPEmail(email, otpCode, userName);

    if (!emailSent) {
      return {
        success: false,
        message: 'Failed to send OTP email. Please try again.',
      };
    }

    console.log(`✅ OTP created and sent: ID ${otpId}`);

    return {
      success: true,
      message: 'OTP sent successfully to your email.',
      otpId,
    };
  } catch (error: any) {
    console.error('❌ Error creating OTP:', error);
    return {
      success: false,
      message: 'Failed to generate OTP. Please try again.',
    };
  }
}

/**
 * Verify OTP code
 */
export async function verifyOTP(
  userId: number,
  otpCode: string
): Promise<{ success: boolean; message: string }> {
  try {
    // Normalize input - trim whitespace and ensure string type
    const normalizedCode = String(otpCode).trim();
    
    console.log(`🔍 Verifying OTP for user ${userId}`);
    console.log(`📥 Input OTP code: "${normalizedCode}" (length: ${normalizedCode.length})`);

    // Find the most recent unverified OTP for this user
    const [rows] = await pool.execute(
      `SELECT id, code, expires_at, attempts, created_at 
       FROM otp_codes 
       WHERE user_id = ? AND verified = FALSE 
       ORDER BY created_at DESC 
       LIMIT 1`,
      [userId]
    ) as any[];

    if (rows.length === 0) {
      console.log('❌ No OTP found in database');
      return {
        success: false,
        message: 'No OTP found. Please request a new one.',
      };
    }

    const otp = rows[0];
    const dbCode = String(otp.code).trim();
    
    console.log(`📤 Database OTP code: "${dbCode}" (length: ${dbCode.length})`);
    console.log(`⏰ Created at: ${otp.created_at}`);
    console.log(`⏰ Expires at: ${otp.expires_at}`);
    console.log(`⏰ Current time: ${new Date().toISOString()}`);
    console.log(`🔢 Current attempts: ${otp.attempts}/${MAX_OTP_ATTEMPTS}`);

    // Check if OTP has expired
    const expiryDate = new Date(otp.expires_at);
    const currentDate = new Date();
    
    if (expiryDate < currentDate) {
      const expiredBy = Math.round((currentDate.getTime() - expiryDate.getTime()) / 1000);
      console.log(`❌ OTP expired ${expiredBy} seconds ago`);
      await pool.execute('DELETE FROM otp_codes WHERE id = ?', [otp.id]);
      return {
        success: false,
        message: 'OTP has expired. Please request a new one.',
      };
    } else {
      const timeRemaining = Math.round((expiryDate.getTime() - currentDate.getTime()) / 1000);
      console.log(`✅ OTP still valid - ${timeRemaining} seconds remaining`);
    }

    // Check max attempts
    if (otp.attempts >= MAX_OTP_ATTEMPTS) {
      console.log(`❌ Max attempts (${MAX_OTP_ATTEMPTS}) exceeded`);
      await pool.execute('DELETE FROM otp_codes WHERE id = ?', [otp.id]);
      return {
        success: false,
        message: 'Too many failed attempts. Please request a new OTP.',
      };
    }

    // Verify OTP code - case-sensitive comparison
    console.log(`🔐 Comparing: "${normalizedCode}" === "${dbCode}"`);
    
    if (dbCode !== normalizedCode) {
      // Increment failed attempts
      await pool.execute(
        'UPDATE otp_codes SET attempts = attempts + 1 WHERE id = ?',
        [otp.id]
      );

      const remaining = MAX_OTP_ATTEMPTS - (otp.attempts + 1);
      console.log(`❌ OTP code mismatch. ${remaining} attempt(s) remaining`);
      
      return {
        success: false,
        message: `Invalid OTP code. ${remaining} attempt(s) remaining.`,
      };
    }

    // OTP is valid - mark as verified
    await pool.execute(
      'UPDATE otp_codes SET verified = TRUE, verified_at = NOW() WHERE id = ?',
      [otp.id]
    );

    console.log(`✅ OTP verified successfully for user ${userId}`);

    return {
      success: true,
      message: 'OTP verified successfully.',
    };
  } catch (error: any) {
    console.error('❌ Error verifying OTP:', error);
    return {
      success: false,
      message: 'Failed to verify OTP. Please try again.',
    };
  }
}

/**
 * Resend OTP (delete old and create new)
 */
export async function resendOTP(
  userId: number,
  email: string,
  userName?: string
): Promise<{ success: boolean; message: string }> {
  console.log(`🔄 Resending OTP for user ${userId}`);
  return await createAndSendOTP(userId, email, 'login', userName);
}

/**
 * Clean up expired OTPs
 */
export async function cleanupExpiredOTPs(): Promise<void> {
  try {
    const [result] = await pool.execute(
      'DELETE FROM otp_codes WHERE expires_at < NOW() OR verified = TRUE'
    ) as any[];
    console.log(`🧹 Cleaned up ${result.affectedRows} expired/used OTP codes`);
  } catch (error: any) {
    console.error('❌ Error cleaning up OTPs:', error);
  }
}

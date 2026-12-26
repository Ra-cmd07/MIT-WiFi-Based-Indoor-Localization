# OTP Verification Fix - Debugging Guide

## Changes Made

### 1. Enhanced OTP Verification Logging (`services/otpService.ts`)

**What was fixed:**
- Added detailed logging to track exact OTP codes during creation and verification
- Normalized OTP code comparison with `String().trim()` to handle whitespace
- Added timezone-aware expiry checking with detailed time remaining logs
- Log database OTP vs input OTP with type and length information

**Logging now shows:**
```
🔐 Creating OTP for user 1, email: user@example.com
📧 Generated OTP code: 621979 (length: 6)
⏰ Current time: 2025-01-29T10:30:00.000Z
⏰ Expires at: 2025-01-29 10:35:00 (5 minutes from now)

🔍 Verifying OTP for user 1
📥 Input OTP code: "621979" (length: 6)
📤 Database OTP code: "621979" (length: 6)
⏰ Created at: Wed Jan 29 2025 10:30:00 GMT+0800
⏰ Expires at: Wed Jan 29 2025 10:35:00 GMT+0800
⏰ Current time: 2025-01-29T02:32:15.123Z
✅ OTP still valid - 165 seconds remaining
🔢 Current attempts: 0/5
🔐 Comparing: "621979" === "621979"
✅ OTP verified successfully for user 1
```

### 2. Enhanced Controller Logging (`controllers/secureAuthController.ts`)

**What was fixed:**
- Added detailed request logging showing userId, otpCode type, and length
- Log IP address and user agent for security tracking

**Logging now shows:**
```
🔍 OTP Verification Request:
   User ID: 1
   OTP Code: "621979" (type: string, length: 6)
   IP: ::1
❌ OTP verification failed: Invalid OTP code. 4 attempt(s) remaining.
```

### 3. Email Service Logging (`services/emailService.ts`)

**What was fixed:**
- Log exact OTP code being sent via email with type and length
- Helps verify consistency between generated and emailed OTP

**Logging now shows:**
```
📧 Sending OTP to: user@example.com
📤 OTP Code being sent: "621979" (type: string, length: 6)
✅ OTP email sent successfully to user@example.com
```

## Testing Instructions

### Step 1: Start the Backend Server

```bash
cd "c:\Users\Windows 11\Downloads\Capstone 3\GUARD---CAPSTONE-guard-backend"
npm start
```

### Step 2: Monitor Backend Logs

Keep the terminal open to see real-time logs. Watch for:

1. **When OTP is generated** (after entering username/password):
   ```
   🔐 Creating OTP for user X, email: ...
   📧 Generated OTP code: XXXXXX (length: 6)
   📤 OTP Code being sent: "XXXXXX" (type: string, length: 6)
   ```

2. **When OTP is verified** (after entering OTP code):
   ```
   🔍 OTP Verification Request:
      User ID: X
      OTP Code: "XXXXXX" (type: string, length: 6)
   📥 Input OTP code: "XXXXXX" (length: 6)
   📤 Database OTP code: "XXXXXX" (length: 6)
   🔐 Comparing: "XXXXXX" === "XXXXXX"
   ```

### Step 3: Test Login Flow

1. Open frontend: http://localhost:3000/login (or your frontend URL)
2. Enter credentials: `Attendbox` / `Cloud#2026`
3. **Check backend logs** - note the generated OTP code
4. Check your email for the OTP code
5. **Compare**: Does the OTP in email match the OTP in logs?
6. Enter the OTP code from email (or use the one from logs)
7. **Check backend logs again** - look for the comparison result

### Step 4: Identify the Issue

Based on the logs, you'll see one of these scenarios:

#### Scenario A: OTP Codes Match but Still Fails
```
📤 Database OTP code: "621979" (length: 6)
📥 Input OTP code: "621979" (length: 6)
🔐 Comparing: "621979" === "621979"
❌ OTP code mismatch  <-- This shouldn't happen!
```
**Root cause:** Database encoding issue or hidden characters

#### Scenario B: OTP Codes Don't Match
```
📤 Database OTP code: "621979" (length: 6)
📥 Input OTP code: "123456" (length: 6)
🔐 Comparing: "621979" === "123456"
❌ OTP code mismatch
```
**Root cause:** Wrong OTP entered or email not sent correctly

#### Scenario C: OTP Expired
```
⏰ Expires at: Wed Jan 29 2025 10:35:00 GMT+0800
⏰ Current time: 2025-01-29T02:36:15.123Z
❌ OTP expired 75 seconds ago
```
**Root cause:** Timezone issue or took too long to enter OTP

#### Scenario D: Type Mismatch
```
📥 Input OTP code: "621979" (type: string, length: 6)
📤 Database OTP code: "621979" (type: number, length: undefined)
```
**Root cause:** Database column type issue (should be VARCHAR, not INT)

## Common Issues and Solutions

### Issue 1: "No OTP found in database"

**Possible causes:**
- OTP was not saved to database
- User ID mismatch between login and verification
- Previous OTP was deleted

**Solution:** Check if OTP creation succeeded:
```
✅ OTP created and sent: ID 123
```

### Issue 2: "OTP has expired"

**Possible causes:**
- Timezone difference between server and database
- Took more than 5 minutes to enter OTP
- System clock is incorrect

**Solution:** Check the time logs:
- Look at "Current time" vs "Expires at"
- Verify timezone consistency (should both be UTC or both be local)

### Issue 3: "Invalid OTP code"

**Possible causes:**
- Typo when entering OTP
- OTP in email is different from database
- Hidden characters or whitespace
- Database encoding issue

**Solution:** 
1. Copy-paste OTP from backend logs (not from email)
2. Check if OTP in email matches OTP in logs
3. Check database column encoding: `SHOW CREATE TABLE otp_codes;`

### Issue 4: Page restarts on error

**Frontend issue:** The error response (401) might be triggering an authentication redirect.

**Check:** Look at browser console for errors:
```javascript
// If you see this, it's a session/auth issue
Uncaught Error: Unauthorized
  at AuthContext.js:...
```

**Solution:** The backend logging will help identify if it's a real OTP error or session issue.

## Database Verification

If issues persist, check the database directly:

```sql
-- Check OTP table structure
SHOW CREATE TABLE otp_codes;

-- Expected structure:
-- code VARCHAR(10) NOT NULL  <-- Should be VARCHAR, not INT

-- Check active OTPs for a user
SELECT id, user_id, code, purpose, 
       created_at, expires_at, 
       attempts, verified,
       TIMESTAMPDIFF(SECOND, NOW(), expires_at) as seconds_remaining
FROM otp_codes 
WHERE user_id = 1 
  AND verified = FALSE
ORDER BY created_at DESC;

-- Check if OTP matches
SELECT code, 
       code = '621979' as exact_match,
       TRIM(code) = '621979' as trimmed_match,
       LENGTH(code) as code_length,
       CHAR_LENGTH(code) as char_length
FROM otp_codes 
WHERE user_id = 1 
  AND verified = FALSE
ORDER BY created_at DESC 
LIMIT 1;
```

## Expected Successful Flow

```
# Backend Terminal:
🔐 Creating OTP for user 1, email: user@example.com
📧 Generated OTP code: 621979 (length: 6)
⏰ Expires at: 2025-01-29 10:35:00 (5 minutes from now)
📤 OTP Code being sent: "621979" (type: string, length: 6)
✅ OTP email sent successfully to user@example.com

[User enters OTP: 621979]

🔍 OTP Verification Request:
   User ID: 1
   OTP Code: "621979" (type: string, length: 6)
📥 Input OTP code: "621979" (length: 6)
📤 Database OTP code: "621979" (length: 6)
✅ OTP still valid - 165 seconds remaining
🔢 Current attempts: 0/5
🔐 Comparing: "621979" === "621979"
✅ OTP verified successfully for user 1
✅ Login successful for user: Attendbox
```

## Next Steps

After running the test with these enhanced logs:

1. **Share the backend logs** showing the OTP creation and verification attempt
2. **Note any discrepancies** between generated, emailed, and verified OTP codes
3. **Check the timer values** in the logs to identify timezone issues
4. **Verify database schema** if OTP codes don't match despite being identical

This detailed logging will pinpoint the exact issue causing the OTP verification failure.

/**
 * BLE Proximity SMS Notification Controller
 * 
 * Automatically sends SMS notifications to parents when students enter/exit zones
 * detected via BLE proximity (≤ 3m = WITHIN_RANGE)
 * 
 * Features:
 * - Immediate SMS on zone entry
 * - 2-minute cooldown before confirming exit (prevents false exits due to BLE fluctuation)
 * - No attendance record creation (notification only)
 * - Uses existing GSM polling architecture
 */

import { Request, Response } from 'express';
import pool from '../lib/db';
import { RowDataPacket, ResultSetHeader } from 'mysql2';

// ==================== TYPES ====================

interface StudentZoneState {
  status: 'OUT_OF_ZONE' | 'IN_ZONE' | 'EXIT_PENDING';
  last_entry_time: Date | null;
  last_exit_time: Date | null;
  exit_timer_id: NodeJS.Timeout | null;
  room_name: string | null;
  anchor_id: number | null;
}

interface BLEPositionUpdate {
  student_id: number;
  anchor_id: number;
  proximity_zone: 'CLOSE' | 'WITHIN_RANGE' | 'OUT_OF_RANGE';
  distance: number;
  room_name?: string;
  timestamp: Date;
}

// ==================== STATE TRACKING ====================

// In-memory state: student_id -> zone state
const studentZoneStates = new Map<number, StudentZoneState>();

// Exit cooldown duration (2 minutes in milliseconds)
const EXIT_COOLDOWN_MS = 2 * 60 * 1000;

// ==================== HELPER FUNCTIONS ====================

/**
 * Get parent phone numbers for a student
 */
async function getParentPhones(studentId: number): Promise<Array<{ phone: string; name: string }>> {
  const [parents] = await pool.query<RowDataPacket[]>(
    `SELECT p.contact as phone, p.name as name
     FROM parent_student ps
     JOIN parents p ON ps.parent_id = p.id
     WHERE ps.student_id = ?
       AND p.contact IS NOT NULL 
       AND p.contact != ''`,
    [studentId]
  );
  
  return parents.map((p: any) => ({ phone: p.phone, name: p.name }));
}

/**
 * Get student name by ID
 */
async function getStudentName(studentId: number): Promise<string> {
  const [students] = await pool.query<RowDataPacket[]>(
    `SELECT name FROM students WHERE id = ? LIMIT 1`,
    [studentId]
  );
  
  if (students.length === 0) {
    return `Student ${studentId}`;
  }
  
  return students[0].name;
}

/**
 * Convert phone number to international format for GSM
 * 0917... → +63917...
 */
function formatPhoneNumber(phone: string): string {
  // Remove all non-digit characters
  let cleaned = phone.replace(/\D/g, '');
  
  // If starts with 0, replace with +63
  if (cleaned.startsWith('0')) {
    cleaned = '+63' + cleaned.substring(1);
  }
  // If starts with 63 (but not +63), add +
  else if (cleaned.startsWith('63') && !cleaned.startsWith('+63')) {
    cleaned = '+' + cleaned;
  }
  // If doesn't start with + or 63, assume PH and add +63
  else if (!cleaned.startsWith('+') && !cleaned.startsWith('63')) {
    cleaned = '+63' + cleaned;
  }
  
  return cleaned;
}

/**
 * Queue SMS for GSM module to send
 */
async function queueSMS(
  phone: string,
  message: string,
  studentId: number,
  priority: 'normal' | 'high' = 'high'
): Promise<boolean> {
  try {
    const internationalPhone = formatPhoneNumber(phone);
    
    await pool.query<ResultSetHeader>(
      `INSERT INTO sms_queue 
       (phone_number, message, student_id, priority, status, created_at) 
       VALUES (?, ?, ?, ?, 'pending', NOW())`,
      [internationalPhone, message, studentId, priority]
    );
    
    console.log(`📩 [BLE SMS] Queued for ${internationalPhone}: ${message.substring(0, 60)}...`);
    return true;
    
  } catch (error) {
    console.error(`❌ [BLE SMS] Failed to queue SMS:`, error);
    return false;
  }
}

/**
 * Send entry SMS notifications to all parents
 */
async function sendEntrySMS(
  studentId: number,
  studentName: string,
  roomName: string
): Promise<void> {
  const parents = await getParentPhones(studentId);
  
  if (parents.length === 0) {
    console.log(`⚠️  [BLE SMS] No parents found for ${studentName} (ID: ${studentId})`);
    return;
  }
  
  // Format: "Your child Bernie has entered ClassroomIT3R3 2026-09-09 at 14:35:22."
  const now = new Date();
  const dateStr = now.toISOString().split('T')[0]; // YYYY-MM-DD
  const timeStr = now.toTimeString().split(' ')[0]; // HH:MM:SS
  
  const message = `Your child ${studentName} has entered ${roomName} ${dateStr} at ${timeStr}.`;
  
  // Queue SMS for each parent
  for (const parent of parents) {
    await queueSMS(parent.phone, message, studentId, 'high');
  }
  
  console.log(`✅ [BLE SMS] Entry notifications queued for ${studentName} → ${parents.length} parent(s)`);
}

/**
 * Send exit SMS notifications to all parents
 */
async function sendExitSMS(
  studentId: number,
  studentName: string,
  roomName: string
): Promise<void> {
  const parents = await getParentPhones(studentId);
  
  if (parents.length === 0) {
    console.log(`⚠️  [BLE SMS] No parents found for ${studentName} (ID: ${studentId})`);
    return;
  }
  
  // Format: "Your child Bernie has exited ClassroomIT3R3 2026-09-09 at 14:40:15."
  const now = new Date();
  const dateStr = now.toISOString().split('T')[0]; // YYYY-MM-DD
  const timeStr = now.toTimeString().split(' ')[0]; // HH:MM:SS
  
  const message = `Your child ${studentName} has exited ${roomName} ${dateStr} at ${timeStr}.`;
  
  // Queue SMS for each parent
  for (const parent of parents) {
    await queueSMS(parent.phone, message, studentId, 'high');
  }
  
  console.log(`✅ [BLE SMS] Exit notifications queued for ${studentName} → ${parents.length} parent(s)`);
}

/**
 * Get room name from anchor ID
 */
function getRoomName(anchorId: number): string {
  // Map anchor IDs to room names
  const roomMap: { [key: number]: string } = {
    1: 'ClassroomIT3R3',
    2: 'ClassroomIT3R3',
    3: 'ClassroomIT3R3',
  };
  
  return roomMap[anchorId] || 'ClassroomIT3R3';
}

// ==================== MAIN CONTROLLER ====================

/**
 * Process BLE position update and trigger SMS if needed
 * 
 * Called by trilateration server when student position updates
 * 
 * Request body:
 * {
 *   student_id: number,
 *   anchor_id: number,
 *   proximity_zone: 'CLOSE' | 'WITHIN_RANGE' | 'OUT_OF_RANGE',
 *   distance: number,
 *   timestamp: Date
 * }
 */
export const processBLEPositionUpdate = async (req: Request, res: Response) => {
  try {
    const {
      student_id,
      anchor_id,
      proximity_zone,
      distance,
      timestamp = new Date()
    }: BLEPositionUpdate = req.body;
    
    // Validate required fields
    if (!student_id || !anchor_id || !proximity_zone) {
      return res.status(400).json({
        error: 'student_id, anchor_id, and proximity_zone are required'
      });
    }
    
    // Get or initialize state for this student
    let state = studentZoneStates.get(student_id);
    
    if (!state) {
      // First time seeing this student - initialize state
      state = {
        status: 'OUT_OF_ZONE',
        last_entry_time: null,
        last_exit_time: null,
        exit_timer_id: null,
        room_name: null,
        anchor_id: null
      };
      studentZoneStates.set(student_id, state);
    }
    
    const roomName = getRoomName(anchor_id);
    const studentName = await getStudentName(student_id);
    
    // Determine if student is in zone (CLOSE or WITHIN_RANGE = in zone)
    const isInZone = proximity_zone === 'CLOSE' || proximity_zone === 'WITHIN_RANGE';
    
    console.log(`📍 [BLE SMS] ${studentName} (ID:${student_id}) | Zone: ${proximity_zone} (${distance.toFixed(2)}m) | State: ${state.status} | Room: ${roomName}`);
    
    // ══════════════════════════════════════════════════════════════
    // STATE MACHINE: Handle zone entry/exit with 2-minute cooldown
    // ══════════════════════════════════════════════════════════════
    
    if (isInZone && state.status !== 'IN_ZONE') {
      // ──────────────────────────────────────────────────────────
      // ENTRY DETECTED: Student entered zone
      // ──────────────────────────────────────────────────────────
      
      // Cancel any pending exit timer
      if (state.exit_timer_id) {
        clearTimeout(state.exit_timer_id);
        state.exit_timer_id = null;
        console.log(`⏹️  [BLE SMS] Exit timer cancelled - ${studentName} re-entered before 2-min cooldown`);
      }
      
      // Update state
      state.status = 'IN_ZONE';
      state.last_entry_time = new Date(timestamp);
      state.room_name = roomName;
      state.anchor_id = anchor_id;
      
      // Send entry SMS immediately
      console.log(`🚪➡️  [BLE SMS] ENTRY: ${studentName} entered ${roomName}`);
      await sendEntrySMS(student_id, studentName, roomName);
      
    } else if (!isInZone && state.status === 'IN_ZONE') {
      // ──────────────────────────────────────────────────────────
      // EXIT DETECTED: Student left zone - start 2-minute timer
      // ──────────────────────────────────────────────────────────
      
      state.status = 'EXIT_PENDING';
      state.last_exit_time = new Date(timestamp);
      
      console.log(`🚪⬅️  [BLE SMS] EXIT PENDING: ${studentName} left ${roomName} - starting 2-min cooldown`);
      
      // Start 2-minute countdown
      state.exit_timer_id = setTimeout(async () => {
        // After 2 minutes, check if student is still out of zone
        const currentState = studentZoneStates.get(student_id);
        
        if (currentState && currentState.status === 'EXIT_PENDING') {
          // Student is still out - confirm exit and send SMS
          currentState.status = 'OUT_OF_ZONE';
          currentState.exit_timer_id = null;
          
          console.log(`✅ [BLE SMS] EXIT CONFIRMED: ${studentName} stayed out for 2 minutes`);
          await sendExitSMS(student_id, studentName, currentState.room_name || roomName);
          
        } else {
          // Student re-entered during cooldown - no exit SMS
          console.log(`🔄 [BLE SMS] Exit cancelled - ${studentName} re-entered during cooldown`);
        }
        
      }, EXIT_COOLDOWN_MS);
      
    } else if (!isInZone && state.status === 'EXIT_PENDING') {
      // ──────────────────────────────────────────────────────────
      // STILL OUT: Student remains out of zone - wait for timer
      // ──────────────────────────────────────────────────────────
      console.log(`⏳ [BLE SMS] ${studentName} still out of zone - waiting for 2-min cooldown`);
      
    } else if (isInZone && state.status === 'IN_ZONE') {
      // ──────────────────────────────────────────────────────────
      // STILL IN: Student remains in zone - no action needed
      // ──────────────────────────────────────────────────────────
      // Silent - student is just moving around inside the zone
      
    } else {
      // ──────────────────────────────────────────────────────────
      // OUT_OF_ZONE → OUT_OF_RANGE: Student is out and stays out
      // ──────────────────────────────────────────────────────────
      // Silent - student is away from campus
    }
    
    // ══════════════════════════════════════════════════════════════
    
    // Success response
    res.json({
      success: true,
      student_id,
      zone_status: state.status,
      message: 'Position update processed'
    });
    
  } catch (error) {
    console.error('❌ [BLE SMS] Error processing position update:', error);
    res.status(500).json({
      error: 'Failed to process BLE position update'
    });
  }
};

/**
 * Get current zone states (for monitoring/debugging)
 */
export const getZoneStates = async (req: Request, res: Response) => {
  try {
    const states: any[] = [];
    
    for (const [studentId, state] of studentZoneStates.entries()) {
      const studentName = await getStudentName(studentId);
      
      states.push({
        student_id: studentId,
        student_name: studentName,
        status: state.status,
        room_name: state.room_name,
        anchor_id: state.anchor_id,
        last_entry_time: state.last_entry_time,
        last_exit_time: state.last_exit_time,
        has_exit_timer: state.exit_timer_id !== null
      });
    }
    
    res.json({
      total_tracked: states.length,
      states
    });
    
  } catch (error) {
    console.error('❌ [BLE SMS] Error fetching zone states:', error);
    res.status(500).json({
      error: 'Failed to fetch zone states'
    });
  }
};

/**
 * Clear zone state for a student (for testing/debugging)
 */
export const clearStudentState = async (req: Request, res: Response) => {
  try {
    const { student_id } = req.params;
    const studentIdStr = Array.isArray(student_id) ? student_id[0] : student_id;
    const studentIdNum = parseInt(studentIdStr);
    
    if (isNaN(studentIdNum)) {
      return res.status(400).json({ error: 'Invalid student_id' });
    }
    
    const state = studentZoneStates.get(studentIdNum);
    
    if (!state) {
      return res.status(404).json({ error: 'Student state not found' });
    }
    
    // Cancel any pending exit timer
    if (state.exit_timer_id) {
      clearTimeout(state.exit_timer_id);
    }
    
    // Remove from tracking
    studentZoneStates.delete(studentIdNum);
    
    console.log(`🗑️  [BLE SMS] Cleared state for student ID ${studentIdNum}`);
    
    res.json({
      success: true,
      message: `State cleared for student ID ${studentIdNum}`
    });
    
  } catch (error) {
    console.error('❌ [BLE SMS] Error clearing student state:', error);
    res.status(500).json({
      error: 'Failed to clear student state'
    });
  }
};


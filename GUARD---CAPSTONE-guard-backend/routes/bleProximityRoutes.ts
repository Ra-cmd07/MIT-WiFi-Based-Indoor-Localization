/**
 * BLE Proximity SMS Notification Routes
 * 
 * Endpoints for automatic SMS notifications based on BLE proximity detection
 */

import express from 'express';
import {
  processBLEPositionUpdate,
  getZoneStates,
  clearStudentState
} from '../controllers/bleProximityNotificationController';

const router = express.Router();

/**
 * POST /api/ble-proximity/update
 * Process BLE position update and trigger SMS if needed
 * Called by trilateration server when student position changes
 */
router.post('/update', processBLEPositionUpdate);

/**
 * GET /api/ble-proximity/states
 * Get current zone states for all tracked students (monitoring/debugging)
 */
router.get('/states', getZoneStates);

/**
 * DELETE /api/ble-proximity/state/:student_id
 * Clear zone state for a specific student (testing/debugging)
 */
router.delete('/state/:student_id', clearStudentState);

export default router;


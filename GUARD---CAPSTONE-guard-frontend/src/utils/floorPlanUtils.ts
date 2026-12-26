/**
 * Floor Plan Utilities
 * Converts GPS coordinates to floor plan pixel positions and vice versa
 */

// Anchor GPS coordinates (from Python server)
export const ANCHOR_GPS_POSITIONS = {
  1: { lat: 8.4857, lng: 124.6565 },
  2: { lat: 8.4857, lng: 124.6565 + (5 * 0.000011) },
  3: { lat: 8.4857 + (4.33 * 0.000009), lng: 124.6565 + (2.5 * 0.000011) },
};

// Anchor positions on floor plan (percentage: 0-100)
export const ANCHOR_FLOOR_PLAN_POSITIONS = {
  1: { x: 10, y: 20, name: 'Anchor 1' },   // Front-left (Cabinet area)
  2: { x: 90, y: 20, name: 'Anchor 2' },   // Front-right (Windows area)
  3: { x: 50, y: 90, name: 'Anchor 3' },   // Back-center (Door area)
};

// Floor plan bounds (GPS coordinates of room corners)
export const FLOOR_PLAN_BOUNDS = {
  north: 8.4858,
  south: 8.4856,
  east: 124.6567,
  west: 124.6563,
};

/**
 * Convert GPS coordinates to floor plan percentage position
 * @param lat Latitude
 * @param lng Longitude
 * @returns {x, y} Percentage position (0-100)
 */
export function gpsToFloorPlanPosition(lat: number, lng: number): { x: number; y: number } {
  const { north, south, east, west } = FLOOR_PLAN_BOUNDS;

  // Calculate percentage position
  const x = ((lng - west) / (east - west)) * 100;
  const y = ((north - lat) / (north - south)) * 100; // Inverted Y-axis (map vs image)

  // Clamp to 0-100 range
  return {
    x: Math.max(0, Math.min(100, x)),
    y: Math.max(0, Math.min(100, y)),
  };
}

/**
 * Convert floor plan percentage position to GPS coordinates
 * @param x Percentage X position (0-100)
 * @param y Percentage Y position (0-100)
 * @returns {lat, lng} GPS coordinates
 */
export function floorPlanToGpsPosition(x: number, y: number): { lat: number; lng: number } {
  const { north, south, east, west } = FLOOR_PLAN_BOUNDS;

  const lng = west + (x / 100) * (east - west);
  const lat = north - (y / 100) * (north - south); // Inverted Y-axis

  return { lat, lng };
}

/**
 * Calculate distance between two points in meters
 * @param x1 First point X percentage
 * @param y1 First point Y percentage
 * @param x2 Second point X percentage
 * @param y2 Second point Y percentage
 * @returns Distance in meters (approximate)
 */
export function calculateFloorPlanDistance(
  x1: number,
  y1: number,
  x2: number,
  y2: number
): number {
  // Convert percentage differences to GPS coordinates
  const { north, south, east, west } = FLOOR_PLAN_BOUNDS;

  const latDiff = ((y2 - y1) / 100) * (north - south);
  const lngDiff = ((x2 - x1) / 100) * (east - west);

  // Haversine approximation for small distances
  const R = 6371000; // Earth radius in meters
  const latAvg = (north + south) / 2;

  const dx = lngDiff * Math.cos((latAvg * Math.PI) / 180) * R * (Math.PI / 180);
  const dy = latDiff * R * (Math.PI / 180);

  return Math.sqrt(dx * dx + dy * dy);
}

/**
 * Get anchor data for floor plan display
 * @param anchorData Anchor data from backend (optional)
 * @returns Array of anchor objects with positions and status
 */
export function getAnchorsForFloorPlan(anchorData?: any[]): Array<{
  id: number;
  name: string;
  x: number;
  y: number;
  status: 'active' | 'warning' | 'offline';
}> {
  return [1, 2, 3].map((id) => {
    const position = ANCHOR_FLOOR_PLAN_POSITIONS[id as keyof typeof ANCHOR_FLOOR_PLAN_POSITIONS];
    const anchor = anchorData?.find((a) => a.id === id || a.anchor_id === id);

    return {
      id,
      name: position.name,
      x: position.x,
      y: position.y,
      status: anchor ? (anchor.is_active ? 'active' : 'offline') : 'offline',
    };
  });
}

/**
 * Convert student GPS position to floor plan position
 * @param studentData Student data with lat/lng
 * @returns Student object for floor plan display
 */
export function getStudentForFloorPlan(studentData: {
  id: number;
  name: string;
  lat: number;
  lng: number;
  color?: string;
}): {
  id: number;
  name: string;
  x: number;
  y: number;
  color: string;
} {
  const { x, y } = gpsToFloorPlanPosition(studentData.lat, studentData.lng);

  return {
    id: studentData.id,
    name: studentData.name,
    x,
    y,
    color: studentData.color || '#9c27b0', // Default purple
  };
}

/**
 * Check if a GPS coordinate is inside the floor plan bounds
 * @param lat Latitude
 * @param lng Longitude
 * @returns true if inside room bounds
 */
export function isInsideRoom(lat: number, lng: number): boolean {
  const { north, south, east, west } = FLOOR_PLAN_BOUNDS;
  return lat >= south && lat <= north && lng >= west && lng <= east;
}

/**
 * Calculate optimal anchor placement for trilateration
 * @returns Array of optimal anchor positions with coverage info
 */
export function getOptimalAnchorPlacement(): Array<{
  id: number;
  name: string;
  position: string;
  x: number;
  y: number;
  coverage: string;
}> {
  return [
    {
      id: 1,
      name: 'Anchor 1',
      position: 'Front-left corner (Cabinet area)',
      x: 10,
      y: 20,
      coverage: 'Front-left quadrant',
    },
    {
      id: 2,
      name: 'Anchor 2',
      position: 'Front-right corner (Windows area)',
      x: 90,
      y: 20,
      coverage: 'Front-right quadrant',
    },
    {
      id: 3,
      name: 'Anchor 3',
      position: 'Back-center (Door area)',
      x: 50,
      y: 90,
      coverage: 'Back half of room',
    },
  ];
}

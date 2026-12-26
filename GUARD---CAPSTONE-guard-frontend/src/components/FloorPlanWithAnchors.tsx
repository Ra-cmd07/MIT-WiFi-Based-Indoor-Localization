import React, { useEffect, useState } from 'react';
import { Box, Typography } from '@mui/material';

interface Anchor {
  id: number;
  name: string;
  x: number; // Percentage position (0-100)
  y: number; // Percentage position (0-100)
  status: 'active' | 'warning' | 'offline';
}

interface Student {
  id: number;
  name: string;
  x: number; // Percentage position (0-100)
  y: number; // Percentage position (0-100)
  color: string;
}

interface ConnectionLine {
  fromX: number;
  fromY: number;
  toX: number;
  toY: number;
  distance: number;
}

interface FloorPlanWithAnchorsProps {
  floorPlanImage: string;
  anchors: Anchor[];
  students: Student[];
  showConnectionLines?: boolean;
  showDistanceLabels?: boolean;
  highlightedAnchor?: number | null;
}

export default function FloorPlanWithAnchors({
  floorPlanImage,
  anchors,
  students,
  showConnectionLines = true,
  showDistanceLabels = true,
  highlightedAnchor = null,
}: FloorPlanWithAnchorsProps) {
  const [containerSize, setContainerSize] = useState({ width: 0, height: 0 });

  useEffect(() => {
    const updateSize = () => {
      const container = document.getElementById('floor-plan-container');
      if (container) {
        setContainerSize({
          width: container.offsetWidth,
          height: container.offsetHeight,
        });
      }
    };

    updateSize();
    window.addEventListener('resize', updateSize);
    return () => window.removeEventListener('resize', updateSize);
  }, []);

  // Calculate connection lines
  const connectionLines: ConnectionLine[] = [];
  if (showConnectionLines) {
    students.forEach((student) => {
      anchors.forEach((anchor) => {
        const dx = (anchor.x - student.x) / 100 * containerSize.width;
        const dy = (anchor.y - student.y) / 100 * containerSize.height;
        const distance = Math.sqrt(dx * dx + dy * dy) / 100; // Convert to meters (approximate)

        connectionLines.push({
          fromX: student.x,
          fromY: student.y,
          toX: anchor.x,
          toY: anchor.y,
          distance: distance,
        });
      });
    });
  }

  const getAnchorColor = (status: string) => {
    switch (status) {
      case 'active': return '#4caf50'; // Green
      case 'warning': return '#ff9800'; // Orange
      case 'offline': return '#f44336'; // Red
      default: return '#9e9e9e'; // Gray
    }
  };

  return (
    <Box
      id="floor-plan-container"
      sx={{
        position: 'relative',
        width: '100%',
        height: '100%',
        minHeight: '500px',
        background: '#f5f5f5',
        borderRadius: 2,
        overflow: 'hidden',
      }}
    >
      {/* Floor plan background image */}
      <img
        src={floorPlanImage}
        alt="Classroom Floor Plan"
        style={{
          width: '100%',
          height: '100%',
          objectFit: 'contain',
          display: 'block',
        }}
      />

      {/* SVG overlay for connection lines */}
      {showConnectionLines && containerSize.width > 0 && (
        <svg
          style={{
            position: 'absolute',
            top: 0,
            left: 0,
            width: '100%',
            height: '100%',
            pointerEvents: 'none',
            zIndex: 1,
          }}
        >
          {connectionLines.map((line, index) => {
            const midX = (line.fromX + line.toX) / 2;
            const midY = (line.fromY + line.toY) / 2;

            return (
              <g key={index}>
                {/* Connection line */}
                <line
                  x1={`${line.fromX}%`}
                  y1={`${line.fromY}%`}
                  x2={`${line.toX}%`}
                  y2={`${line.toY}%`}
                  stroke="#999999"
                  strokeWidth="2"
                  strokeDasharray="8, 8"
                  opacity="0.8"
                />

                {/* Distance label */}
                {showDistanceLabels && (
                  <text
                    x={`${midX}%`}
                    y={`${midY}%`}
                    textAnchor="middle"
                    dominantBaseline="middle"
                    style={{
                      fontSize: '11px',
                      fontWeight: 'bold',
                      fill: '#333',
                      background: 'white',
                      padding: '2px 4px',
                    }}
                  >
                    <tspan
                      style={{
                        background: 'rgba(255, 255, 255, 0.95)',
                        padding: '2px 6px',
                        borderRadius: '3px',
                      }}
                    >
                      {line.distance.toFixed(1)}m
                    </tspan>
                  </text>
                )}
              </g>
            );
          })}
        </svg>
      )}

      {/* Anchor markers */}
      {anchors.map((anchor) => (
        <Box
          key={anchor.id}
          sx={{
            position: 'absolute',
            left: `${anchor.x}%`,
            top: `${anchor.y}%`,
            transform: 'translate(-50%, -50%)',
            zIndex: 2,
          }}
        >
          {/* Anchor dot */}
          <Box
            sx={{
              width: highlightedAnchor === anchor.id ? 48 : 40,
              height: highlightedAnchor === anchor.id ? 48 : 40,
              borderRadius: '50%',
              backgroundColor: getAnchorColor(anchor.status),
              border: '3px solid white',
              boxShadow: '0 2px 8px rgba(0, 0, 0, 0.3)',
              cursor: 'pointer',
              transition: 'all 0.3s ease',
              animation: highlightedAnchor === anchor.id ? 'pulse 1.5s infinite' : 'none',
              '&:hover': {
                transform: 'scale(1.2)',
              },
              '@keyframes pulse': {
                '0%, 100%': { opacity: 1, transform: 'scale(1)' },
                '50%': { opacity: 0.7, transform: 'scale(1.1)' },
              },
            }}
          />

          {/* Anchor label */}
          <Typography
            sx={{
              position: 'absolute',
              top: '100%',
              left: '50%',
              transform: 'translateX(-50%)',
              marginTop: '8px',
              background: 'rgba(255, 255, 255, 0.95)',
              padding: '4px 8px',
              borderRadius: '4px',
              fontSize: '12px',
              fontWeight: 'bold',
              color: '#333',
              whiteSpace: 'nowrap',
              boxShadow: '0 2px 4px rgba(0, 0, 0, 0.2)',
            }}
          >
            {anchor.name}
          </Typography>
        </Box>
      ))}

      {/* Student markers */}
      {students.map((student) => (
        <Box
          key={student.id}
          sx={{
            position: 'absolute',
            left: `${student.x}%`,
            top: `${student.y}%`,
            transform: 'translate(-50%, -50%)',
            zIndex: 3,
          }}
        >
          {/* Student dot */}
          <Box
            sx={{
              width: 32,
              height: 32,
              borderRadius: '50%',
              backgroundColor: student.color,
              border: '3px solid white',
              boxShadow: '0 2px 8px rgba(0, 0, 0, 0.3)',
              animation: 'studentPulse 2s infinite',
              '@keyframes studentPulse': {
                '0%, 100%': { opacity: 1 },
                '50%': { opacity: 0.7 },
              },
            }}
          />

          {/* Student name label */}
          <Typography
            sx={{
              position: 'absolute',
              top: '100%',
              left: '50%',
              transform: 'translateX(-50%)',
              marginTop: '8px',
              background: 'rgba(156, 39, 176, 0.95)',
              padding: '4px 8px',
              borderRadius: '4px',
              fontSize: '12px',
              fontWeight: 'bold',
              color: 'white',
              whiteSpace: 'nowrap',
              boxShadow: '0 2px 4px rgba(0, 0, 0, 0.2)',
            }}
          >
            {student.name}
          </Typography>
        </Box>
      ))}

      {/* Distance labels as HTML elements (better than SVG text) */}
      {showDistanceLabels && showConnectionLines && (
        <>
          {connectionLines.map((line, index) => {
            const midX = (line.fromX + line.toX) / 2;
            const midY = (line.fromY + line.toY) / 2;

            return (
              <Box
                key={`label-${index}`}
                sx={{
                  position: 'absolute',
                  left: `${midX}%`,
                  top: `${midY}%`,
                  transform: 'translate(-50%, -50%)',
                  zIndex: 4,
                  background: 'rgba(255, 255, 255, 0.95)',
                  padding: '2px 6px',
                  borderRadius: '3px',
                  fontSize: '11px',
                  fontWeight: 'bold',
                  color: '#333',
                  boxShadow: '0 1px 3px rgba(0, 0, 0, 0.2)',
                  whiteSpace: 'nowrap',
                  pointerEvents: 'none',
                }}
              >
                {line.distance.toFixed(1)}m
              </Box>
            );
          })}
        </>
      )}
    </Box>
  );
}

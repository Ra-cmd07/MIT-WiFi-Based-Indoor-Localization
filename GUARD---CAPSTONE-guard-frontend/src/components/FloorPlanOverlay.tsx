import React from 'react';
import { Box, IconButton, Typography, Paper } from '@mui/material';
import CloseIcon from '@mui/icons-material/Close';
import ArrowBackIcon from '@mui/icons-material/ArrowBack';

interface FloorPlanOverlayProps {
  room: string;
  onClose: () => void;
  children: React.ReactNode;
}

export default function FloorPlanOverlay({
  room,
  onClose,
  children,
}: FloorPlanOverlayProps) {
  return (
    <Box
      sx={{
        position: 'fixed',
        top: 0,
        left: 0,
        width: '100vw',
        height: '100vh',
        backgroundColor: 'rgba(0, 0, 0, 0.5)',
        backdropFilter: 'blur(4px)',
        zIndex: 2000,
        display: 'flex',
        alignItems: 'center',
        justifyContent: 'center',
        animation: 'fadeIn 0.3s ease',
        '@keyframes fadeIn': {
          from: { opacity: 0 },
          to: { opacity: 1 },
        },
      }}
      onClick={onClose}
    >
      <Paper
        elevation={8}
        sx={{
          position: 'relative',
          width: '90%',
          maxWidth: '1200px',
          height: '85vh',
          maxHeight: '900px',
          borderRadius: 3,
          overflow: 'hidden',
          animation: 'slideUp 0.3s ease',
          '@keyframes slideUp': {
            from: { transform: 'translateY(50px)', opacity: 0 },
            to: { transform: 'translateY(0)', opacity: 1 },
          },
        }}
        onClick={(e) => e.stopPropagation()}
      >
        {/* Header */}
        <Box
          sx={{
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'space-between',
            padding: 2,
            borderBottom: '1px solid #e0e0e0',
            backgroundColor: '#f5f5f5',
          }}
        >
          {/* Back button */}
          <IconButton
            onClick={onClose}
            sx={{
              color: '#666',
              '&:hover': {
                backgroundColor: '#e0e0e0',
              },
            }}
          >
            <ArrowBackIcon />
          </IconButton>

          {/* Room title */}
          <Typography
            variant="h6"
            sx={{
              fontWeight: 700,
              color: '#333',
              flex: 1,
              textAlign: 'center',
            }}
          >
            {room} - Floor Plan
          </Typography>

          {/* Close button */}
          <IconButton
            onClick={onClose}
            sx={{
              color: '#666',
              '&:hover': {
                backgroundColor: '#e0e0e0',
              },
            }}
          >
            <CloseIcon />
          </IconButton>
        </Box>

        {/* Floor plan content */}
        <Box
          sx={{
            height: 'calc(100% - 73px)',
            overflow: 'auto',
            padding: 2,
            backgroundColor: '#fafafa',
          }}
        >
          {children}
        </Box>
      </Paper>
    </Box>
  );
}

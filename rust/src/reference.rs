use std::fmt;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct LengthMismatch {
    pub left: usize,
    pub right: usize,
}

impl fmt::Display for LengthMismatch {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "input lengths differ ({} and {})", self.left, self.right)
    }
}

impl std::error::Error for LengthMismatch {}

pub fn vector_add_reference(a: &[u32], b: &[u32]) -> Result<Vec<u32>, LengthMismatch> {
    if a.len() != b.len() {
        return Err(LengthMismatch {
            left: a.len(),
            right: b.len(),
        });
    }
    Ok(a.iter()
        .zip(b)
        .map(|(&left, &right)| left.wrapping_add(right))
        .collect())
}

pub fn vector_mul_reference(a: &[u32], b: &[u32]) -> Result<Vec<u32>, LengthMismatch> {
    if a.len() != b.len() {
        return Err(LengthMismatch {
            left: a.len(),
            right: b.len(),
        });
    }
    Ok(a.iter()
        .zip(b)
        .map(|(&left, &right)| left.wrapping_mul(right))
        .collect())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn addition_wraps_at_u32_boundary() {
        assert_eq!(
            vector_add_reference(&[u32::MAX, u32::MAX - 1, 4], &[1, 3, 5]),
            Ok(vec![0, 1, 9])
        );
    }

    #[test]
    fn multiplication_keeps_low_32_bits() {
        assert_eq!(
            vector_mul_reference(&[u32::MAX, u32::MAX - 1, 9], &[2, 3, 8]),
            Ok(vec![u32::MAX - 1, u32::MAX - 5, 72])
        );
    }

    #[test]
    fn mismatched_lengths_are_reported_for_both_operations() {
        let expected = Err(LengthMismatch { left: 2, right: 1 });
        assert_eq!(vector_add_reference(&[1, 2], &[3]), expected);
        assert_eq!(vector_mul_reference(&[1, 2], &[3]), expected);
    }
}

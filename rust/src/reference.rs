use std::fmt;

const MATRIX_ADDRESS_SPACE_BYTES: u64 = 1u64 << 32;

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

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ReductionReferenceError {
    EmptyInput,
    InvalidBlockSize(usize),
    InputExceedsAddressSpace,
}

impl fmt::Display for ReductionReferenceError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::EmptyInput => f.write_str("reduction input must be non-empty"),
            Self::InvalidBlockSize(size) => write!(
                f,
                "reduction block size must be between 1 and 1024 (got {size})"
            ),
            Self::InputExceedsAddressSpace => {
                f.write_str("reduction input exceeds the global address space")
            }
        }
    }
}

impl std::error::Error for ReductionReferenceError {}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum MatrixReferenceError {
    ZeroDimension,
    DimensionExceedsIndexModel,
    DimensionProductOverflow(&'static str),
    AllocationExceedsAddressSpace(&'static str),
    CombinedAllocationsExceedAddressSpace,
    InputLengthMismatch {
        matrix: &'static str,
        expected: usize,
        actual: usize,
    },
}

impl fmt::Display for MatrixReferenceError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::ZeroDimension => f.write_str("matrix dimensions must be positive"),
            Self::DimensionExceedsIndexModel => {
                f.write_str("matrix dimensions exceed the 32-bit index model")
            }
            Self::DimensionProductOverflow(name) => {
                write!(f, "{name} dimensions overflow")
            }
            Self::AllocationExceedsAddressSpace(name) => {
                write!(f, "{name} exceeds the global address space")
            }
            Self::CombinedAllocationsExceedAddressSpace => {
                f.write_str("combined matrix allocations exceed the global address space")
            }
            Self::InputLengthMismatch {
                matrix,
                expected,
                actual,
            } => write!(
                f,
                "matrix {matrix} input length mismatch (expected {expected}, got {actual})"
            ),
        }
    }
}

impl std::error::Error for MatrixReferenceError {}

pub fn reduction_reference(
    values: &[u32],
    block_size: usize,
) -> Result<Vec<u32>, ReductionReferenceError> {
    if values.is_empty() {
        return Err(ReductionReferenceError::EmptyInput);
    }
    if block_size == 0 || block_size > 1024 {
        return Err(ReductionReferenceError::InvalidBlockSize(block_size));
    }
    if values.len() > u32::MAX as usize || values.len() as u64 > MATRIX_ADDRESS_SPACE_BYTES / 4 {
        return Err(ReductionReferenceError::InputExceedsAddressSpace);
    }
    Ok(values
        .chunks(block_size)
        .map(|block| {
            block
                .iter()
                .fold(0u32, |sum, &value| sum.wrapping_add(value))
        })
        .collect())
}

pub fn matrix_mul_reference(
    a: &[u32],
    b: &[u32],
    rows: u64,
    columns: u64,
    inner: u64,
) -> Result<Vec<u32>, MatrixReferenceError> {
    if rows == 0 || columns == 0 || inner == 0 {
        return Err(MatrixReferenceError::ZeroDimension);
    }
    if [rows, columns, inner]
        .iter()
        .any(|&dimension| dimension > u32::MAX as u64)
    {
        return Err(MatrixReferenceError::DimensionExceedsIndexModel);
    }

    fn checked_elements(
        left: u64,
        right: u64,
        name: &'static str,
    ) -> Result<usize, MatrixReferenceError> {
        let elements = left
            .checked_mul(right)
            .ok_or(MatrixReferenceError::DimensionProductOverflow(name))?;
        let bytes = elements
            .checked_mul(4)
            .ok_or(MatrixReferenceError::DimensionProductOverflow(name))?;
        if bytes == 0 || bytes > MATRIX_ADDRESS_SPACE_BYTES {
            return Err(MatrixReferenceError::AllocationExceedsAddressSpace(name));
        }
        usize::try_from(elements)
            .map_err(|_| MatrixReferenceError::AllocationExceedsAddressSpace(name))
    }

    let a_elements = checked_elements(rows, inner, "matrix A")?;
    let b_elements = checked_elements(inner, columns, "matrix B")?;
    let output_elements = checked_elements(rows, columns, "matrix output")?;
    let total_bytes = (a_elements as u64)
        .checked_add(b_elements as u64)
        .and_then(|sum| sum.checked_add(output_elements as u64))
        .and_then(|sum| sum.checked_mul(4))
        .ok_or(MatrixReferenceError::CombinedAllocationsExceedAddressSpace)?;
    if total_bytes > MATRIX_ADDRESS_SPACE_BYTES {
        return Err(MatrixReferenceError::CombinedAllocationsExceedAddressSpace);
    }
    for (matrix, actual, expected) in [("A", a.len(), a_elements), ("B", b.len(), b_elements)] {
        if actual != expected {
            return Err(MatrixReferenceError::InputLengthMismatch {
                matrix,
                expected,
                actual,
            });
        }
    }

    let rows = rows as usize;
    let columns = columns as usize;
    let inner = inner as usize;
    let mut output = vec![0u32; output_elements];
    for row in 0..rows {
        for column in 0..columns {
            let mut sum = 0u32;
            for k in 0..inner {
                sum = sum.wrapping_add(a[row * inner + k].wrapping_mul(b[k * columns + column]));
            }
            output[row * columns + column] = sum;
        }
    }
    Ok(output)
}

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

    #[test]
    fn reduction_partitions_contiguously_and_wraps_each_block_sum() {
        assert_eq!(
            reduction_reference(&[u32::MAX, 2, 7, u32::MAX, 3], 2),
            Ok(vec![1, 6, 3])
        );
    }

    #[test]
    fn reduction_rejects_empty_input_and_invalid_block_sizes() {
        assert_eq!(
            reduction_reference(&[], 32),
            Err(ReductionReferenceError::EmptyInput)
        );
        assert_eq!(
            reduction_reference(&[1], 0),
            Err(ReductionReferenceError::InvalidBlockSize(0))
        );
        assert_eq!(
            reduction_reference(&[1], 1025),
            Err(ReductionReferenceError::InvalidBlockSize(1025))
        );
    }

    #[test]
    fn matrix_reference_matches_hand_calculated_square_and_rectangular_cases() {
        assert_eq!(
            matrix_mul_reference(&[1, 2, 3, 4], &[5, 6, 7, 8], 2, 2, 2),
            Ok(vec![19, 22, 43, 50])
        );
        assert_eq!(
            matrix_mul_reference(&[1, 2, 3, 4], &[7, 8, 9, 10, 11, 12], 2, 3, 2),
            Ok(vec![27, 30, 33, 61, 68, 75])
        );
    }

    #[test]
    fn matrix_reference_wraps_multiply_accumulate() {
        assert_eq!(
            matrix_mul_reference(&[u32::MAX, u32::MAX], &[2, 3], 1, 1, 2),
            Ok(vec![u32::MAX - 4])
        );
    }

    #[test]
    fn matrix_reference_rejects_mismatches_and_invalid_dimensions() {
        assert!(matches!(
            matrix_mul_reference(&[1], &[1], 2, 1, 1),
            Err(MatrixReferenceError::InputLengthMismatch {
                matrix: "A",
                expected: 2,
                actual: 1
            })
        ));
        assert_eq!(
            matrix_mul_reference(&[], &[], 0, 1, 1),
            Err(MatrixReferenceError::ZeroDimension)
        );
        assert_eq!(
            matrix_mul_reference(&[], &[], u64::MAX, 1, 1),
            Err(MatrixReferenceError::DimensionExceedsIndexModel)
        );
        assert_eq!(
            matrix_mul_reference(&[], &[], 1, u32::MAX as u64, 1),
            Err(MatrixReferenceError::AllocationExceedsAddressSpace(
                "matrix B"
            ))
        );
    }
}
